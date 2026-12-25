#include "client/core/network.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <utility>

#include "engine/map.h"
#include "net/wire.h"

namespace general {

using net::Clock;
using net::encode;
using net::Kind;
using net::Milliseconds;
using net::Reason;

namespace {

const char kHex[] = "0123456789abcdef";

}  // namespace

std::string Ticket::text() const {
  std::string hex;
  for (unsigned char c : token) hex += kHex[c >> 4], hex += kHex[c & 15];
  return hex + " " + std::to_string(room) + " " + address;
}

std::optional<Ticket> Ticket::parse(const std::string& text) {
  const auto a = text.find(' '), b = a == std::string::npos ? a : text.find(' ', a + 1);
  if (b == std::string::npos || a != 2 * net::kTokenBytes) return {};
  Ticket t;
  for (std::size_t i = 0; i < a; i += 2) {
    const auto high = std::string_view(kHex).find(text[i]), low = std::string_view(kHex).find(text[i + 1]);
    if (high == std::string_view::npos || low == std::string_view::npos) return {};
    t.token.push_back(static_cast<char>(high << 4 | low));
  }
  t.room = static_cast<std::uint32_t>(std::strtoul(text.c_str() + a + 1, nullptr, 10));
  t.address = text.substr(b + 1);
  net::Address checked;
  if (!net::Address::parse(t.address, checked)) return {};
  return t;
}

// One connection in its own thread. What happens to it waits in a list for process().
class NetworkClient::Line : public std::enable_shared_from_this<Line> {
public:
  struct Event {
    enum class What { Opened, Message, Closed } what;
    Kind kind{};
    std::string text;
  };

  explicit Line(std::function<void()> wake) : wake_(std::move(wake)), context_(net::clientContext()) {}

  ~Line() {
    io_.stop();
    if (thread_.joinable()) thread_.join();
  }

  void start(const net::Address& address, const net::ConnectionLimits& limits) {
    dialer_ = std::make_shared<net::Dialer>(io_, [this, limits](const std::string& error, asio::ip::tcp::socket socket) {
      if (!error.empty()) return add({Event::What::Closed, {}, error});
      connection_ = std::make_shared<net::Connection>(std::move(socket), context_, limits);
      connection_->onOpen = [this] { add({Event::What::Opened, {}, connection_->fingerprint()}); };
      connection_->onMessage = [this](Kind kind, std::string_view content) { add({Event::What::Message, kind, std::string(content)}); };
      connection_->onClosed = [this](const std::string& why) { add({Event::What::Closed, {}, why}); };
      connection_->start(asio::ssl::stream_base::client);
    });
    asio::post(io_, [this, address] { dialer_->start(address); });
    thread_ = std::thread([this] { io_.run(); });
  }

  void send(std::string frame) {
    asio::post(io_, [this, frame = std::move(frame)]() mutable {
      if (connection_) connection_->send(std::move(frame));
    });
  }

  // Sends what is waiting, but does not keep the player waiting for it.
  static void end(std::shared_ptr<Line> line) {
    line->muted_ = true;
    std::thread([line = std::move(line)]() mutable {
      asio::post(line->io_, [l = line.get()] {
        l->dialer_->cancel();
        if (l->connection_) l->connection_->finish();
      });
      if (line->thread_.joinable()) line->thread_.join();
      line.reset();
    }).detach();
  }

  std::vector<Event> take() {
    const std::lock_guard lock(mutex_);
    return std::exchange(events_, {});
  }

private:
  void add(Event e) {
    if (muted_) return;
    {
      const std::lock_guard lock(mutex_);
      events_.push_back(std::move(e));
    }
    wake_();
  }

  std::function<void()> wake_;
  std::atomic<bool> muted_ = false;
  std::mutex mutex_;
  std::vector<Event> events_;
  asio::io_context io_;
  asio::ssl::context context_;
  std::shared_ptr<net::Dialer> dialer_;
  std::shared_ptr<net::Connection> connection_;
  std::thread thread_;
};

NetworkClient::NetworkClient(std::function<void()> wake) : wake_(std::move(wake)) {}

NetworkClient::~NetworkClient() {
  if (line_) Line::end(std::move(line_));
}

template <class M>
void NetworkClient::send(const M& message) {
  if (line_ && greeted_) line_->send(encode(message));
}

// --- Connecting ---

void NetworkClient::connect(const net::Address& address, const std::string& fingerprint) {
  disconnect();
  address_ = address;
  expected_ = address.fingerprint.empty() ? fingerprint : address.fingerprint;
  stage_ = Stage::Connecting;
  dial();
}

void NetworkClient::resume(const Ticket& ticket, const std::string& fingerprint) {
  net::Address address;
  if (!net::Address::parse(ticket.address, address)) return;
  connect(address, fingerprint);
  ticket_ = ticket;
}

void NetworkClient::disconnect() {
  if (stage_ == Stage::Playing && !lost_) flush();
  if (line_) Line::end(std::move(line_));
  line_.reset();
  forgetRoom();
  ticket_.reset();
  rooms.clear();
  greeted_ = lost_ = false;
  failures_ = 0;
  stage_ = Stage::Offline;
}

void NetworkClient::dial() {
  greeted_ = false;
  line_ = std::make_shared<Line>(wake_);
  line_->start(address_, limits);
}

void NetworkClient::opened(const std::string& fingerprint) {
  serverFingerprint = fingerprint;
  if (!expected_.empty() && expected_ != fingerprint) {
    // Nothing has been sent yet, above all no password and no token.
    const auto ticket = ticket_;
    disconnect();
    ticket_ = ticket;
    return onChange(Change::WrongServer);
  }
  if (expected_.empty()) {
    expected_ = fingerprint;
    onChange(Change::UnknownServer);
    if (!line_) return;
  }
  line_->send(encode(net::Hello{net::kProtocolVersion, "general"}));
}

void NetworkClient::closed(const std::string& why) {
  line_.reset();
  greeted_ = false;
  if (stage_ == Stage::Over) return;  // the result stays
  if (ticket_ && (lost_ || stage_ >= Stage::Waiting)) {
    static constexpr int kPauses[] = {1, 2, 4, 8, 15, 30};
    retryAt_ = Clock::now() + std::chrono::seconds(kPauses[std::min(failures_, 5)]);
    if (failures_ == 0) retryAt_ = Clock::now() + Milliseconds(200);
    ++failures_;
    batches_.clear();
    viewAsked_ = false;
    for (auto& p : pending_) p.sent = false;
    if (std::exchange(lost_, true)) return;
    return onChange(Change::Lost);
  }
  error = why;
  const auto ticket = ticket_;
  disconnect();
  ticket_ = ticket;
  onChange(Change::Failed);
}

void NetworkClient::process() {
  if (const auto line = line_) {
    for (auto& e : line->take()) {
      if (line_ != line) break;  // one of them ended the connection
      switch (e.what) {
        case Line::Event::What::Opened: opened(e.text); break;
        case Line::Event::What::Closed: closed(e.text); break;
        case Line::Event::What::Message:
          try {
            received(e.kind, e.text);
          } catch (const net::WireError& problem) {
            leaveServer(Reason::Protocol);
          }
          break;
      }
    }
  } else if (lost_ && Clock::now() >= retryAt_) {
    dial();
  }
  if (Clock::now() - flushedAt_ >= Milliseconds(100)) flush();
}

void NetworkClient::forgetRoom() {
  room = {};
  me = 0;
  turn = {};
  chat.clear();
  stopped = false;
  if (session) session->onCommand = {};
  session.reset();
  pending_.clear();
  batches_.clear();
  viewAsked_ = false;
  next_ = 1;
}

void NetworkClient::leaveServer(Reason why) {
  if (stage_ == Stage::Over) {
    if (line_) Line::end(std::move(line_));
    return closed({});
  }
  reason = why;
  disconnect();
  onChange(Change::Left);
}

// --- Messages ---

void NetworkClient::received(Kind kind, const std::string& content) {
  if (!greeted_ && kind != Kind::Welcome && kind != Kind::Closing) throw net::WireError("no greeting");
  switch (kind) {
    case Kind::Welcome:
      welcome = net::decode<net::Welcome>(content);
      greeted_ = true;
      if (welcome.version != net::kProtocolVersion) return;  // Closing follows
      if (ticket_) return send(net::Rejoin{ticket_->room, ticket_->token});
      stage_ = Stage::Lobby;
      listRooms();
      return onChange(Change::Connected);
    case Kind::Refused: {
      refusal = net::decode<net::Refused>(content);
      if (refusal.request == Kind::Rejoin) {
        // Too many attempts from the same address will pass; everything else is final.
        if (refusal.reason == Reason::TooManyAttempts) return closed({});
        forgetRoom();
        ticket_.reset();
        lost_ = false;
        stage_ = Stage::Lobby;
        listRooms();
      }
      return onChange(Change::Refused);
    }
    case Kind::RoomList:
      rooms = net::decode<net::RoomList>(content).rooms;
      return onChange(Change::Rooms);
    case Kind::Joined: {
      const auto m = net::decode<net::Joined>(content);
      me = m.player;
      ticket_ = Ticket{address_.text(), m.room, m.token};
      failures_ = 0;
      if (stage_ < Stage::Waiting) stage_ = Stage::Waiting;
      return onChange(std::exchange(lost_, false) ? Change::Restored : Change::Entered);
    }
    case Kind::RoomState:
      room = net::decode<net::RoomState>(content);
      return onChange(Change::Room);
    case Kind::View: return showView(net::decodeView(content));
    case Kind::OrdersDone: {
      const auto m = net::decode<net::OrdersDone>(content);
      if (batches_.empty()) return;
      const auto batch = batches_.front();
      batches_.pop_front();
      if (!session || batch.year != session->state.year || viewAsked_) return;
      std::erase_if(pending_, [&](const auto& p) { return p.sent && p.number <= m.last; });
      if (m.last == batch.last && (!batch.checksum || *batch.checksum == m.checksum)) return;
      viewAsked_ = true;
      return send(net::RequestView{});
    }
    case Kind::TurnState:
      turn = net::decode<net::TurnState>(content);
      turnAt_ = Clock::now();
      return onChange(Change::Turn);
    case Kind::ChatLine:
      chat.push_back(net::decode<net::ChatLine>(content));
      if (chat.size() > 1000) chat.erase(chat.begin());
      return onChange(Change::Chat);
    case Kind::GameOver: {
      const auto m = net::decode<net::GameOver>(content);
      stopped = m.stopped;
      stage_ = Stage::Over;
      if (!session || session->state.countryCount != m.state.countryCount || session->state.map.width != m.state.map.width) throw net::WireError("a result without a game");
      // Now everybody may know everything.
      auto& s = session->state;
      s.outcome = m.state.outcome;
      s.year = m.state.year;
      s.history = m.state.history;
      s.map.owner = m.state.map.owner;
      rebuildCells(s.map, s.countryCount);
      for (int c = 1; c <= s.countryCount; ++c) {
        s.country(c).area = static_cast<int>(s.map.cells[static_cast<std::size_t>(c)].size());
        s.country(c).alive = m.state.country(c).alive;
        s.country(c).destroyed = m.state.country(c).destroyed;
        for (std::size_t k = 0; k < kSciences; ++k) s.country(c).sciences[k].level = m.state.country(c).sciences[k].level;
      }
      ticket_.reset();
      return onChange(Change::GameOver);
    }
    case Kind::Closing: {
      const auto why = net::decode<net::Closing>(content).reason;
      // After a restart the game goes on, so this is like a lost connection.
      if (why == Reason::Restart && ticket_ && stage_ != Stage::Over) return closed({});
      return leaveServer(why);
    }
    default: throw net::WireError("unknown message");
  }
}

void NetworkClient::showView(net::View view) {
  const bool same = session && session->state.year == view.state.year && session->state.outcome == view.state.outcome;
  if (!session) session = std::make_shared<Session>();
  if (turn.year != view.state.year) {
    // The state of the new turn follows; what is known is about the last one.
    turn.finished.clear();
    turn.processing = false;
  }
  session->state = std::move(view.state);
  session->events = std::move(view.events);
  session->oldOwners = std::move(view.oldOwners);
  session->oldNames = std::move(view.oldNames);
  session->current = view.viewer;
  session->onCommand = [this](const Command& c) { record(c); };
  if (stage_ != Stage::Over) stage_ = Stage::Playing;
  viewAsked_ = false;
  if (same) {
    // What the server does not know yet is still valid.
    std::erase_if(pending_, [&](const auto& p) { return p.number <= view.lastOrder; });
    const bool allNew = std::none_of(pending_.begin(), pending_.end(), [](const auto& p) { return p.sent; });
    next_ = view.lastOrder + 1;
    for (auto& p : pending_) {
      execute(session->state, session->current, p.command);
      if (allNew) p.number = next_;
      next_ = p.number + 1;
    }
    for (auto& b : batches_) b.checksum.reset();
    ++corrections;
    return onChange(Change::Corrected);
  }
  pending_.clear();
  next_ = view.lastOrder + 1;
  onChange(Change::NewYear);
}

// --- Orders ---

void NetworkClient::record(const Command& command) {
  // While a slider moves, only its last position counts.
  if (!pending_.empty() && !pending_.back().sent && command.general == 0 && pending_.back().command.general == 0) {
    auto& last = pending_.back().command.order;
    const auto type = command.order.type;
    if (last.type == type && (type == OrderType::SetTroops || type == OrderType::SetScientists) && last.args[0] == command.order.args[0]) {
      last = command.order;
      return;
    }
  }
  pending_.push_back({next_++, command, false});
}

void NetworkClient::flush() {
  flushedAt_ = Clock::now();
  if (stage_ != Stage::Playing || lost_ || !greeted_ || !session) return;
  for (;;) {
    const auto first = std::find_if(pending_.begin(), pending_.end(), [](const auto& p) { return !p.sent; });
    if (first == pending_.end()) return;
    net::Orders message{session->state.year, first->number, {}};
    std::size_t size = 0;
    for (auto p = first; p != pending_.end() && message.commands.size() < static_cast<std::size_t>(net::kMostCommands); ++p) {
      size += 24 + p->command.name.size();
      if (size > net::kLargestFromClient - 100) break;
      message.commands.push_back(p->command);
      p->sent = true;
    }
    Batch batch{message.year, message.first + static_cast<std::uint32_t>(message.commands.size()) - 1, {}};
    if (batch.last == pending_.back().number) batch.checksum = net::ownChecksum(session->state, session->current);
    batches_.push_back(batch);
    send(message);
  }
}

void NetworkClient::endTurn(bool finished) {
  if (stage_ != Stage::Playing || !session) return;
  flush();
  send(net::EndTurn{session->state.year, finished});
}

void NetworkClient::pass() {
  if (stage_ != Stage::Playing || !session) return;
  flush();
  send(net::Pass{session->state.year});
}

// --- The room ---

void NetworkClient::listRooms() { send(net::ListRooms{}); }
void NetworkClient::createRoom(const std::string& nickname, const net::RoomOptions& options, const std::string& password) {
  send(net::CreateRoom{nickname, password, options});
}
void NetworkClient::join(std::uint32_t id, const std::string& nickname, const std::string& password) { send(net::JoinRoom{id, nickname, password}); }
void NetworkClient::setReady(bool ready) { send(net::Ready{ready}); }
void NetworkClient::setOptions(const net::RoomOptions& options) { send(net::SetOptions{options}); }
void NetworkClient::start() { send(net::StartGame{}); }
void NetworkClient::removePlayer(int player) { send(net::RemovePlayer{player}); }
void NetworkClient::setTurnLength(int minutes) { send(net::SetTurnLength{minutes}); }
void NetworkClient::endGame() { send(net::EndGame{}); }
void NetworkClient::say(const std::string& text) { send(net::Chat{text}); }

void NetworkClient::leaveRoom() {
  if (stage_ < Stage::Waiting) return;
  flush();
  send(net::LeaveRoom{});
  forgetRoom();
  ticket_.reset();
  lost_ = false;
  if (!greeted_) return disconnect();
  stage_ = Stage::Lobby;
  listRooms();
}

bool NetworkClient::hasFinished() const { return std::find(turn.finished.begin(), turn.finished.end(), me) != turn.finished.end(); }

int NetworkClient::secondsLeft() const {
  if (!turn.limited || turn.paused || turn.processing) return turn.seconds;
  const auto gone = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - turnAt_).count();
  return std::max(0, turn.seconds - static_cast<int>(gone));
}

const net::PlayerInfo* NetworkClient::player(int id) const {
  const auto it = std::find_if(room.players.begin(), room.players.end(), [&](const auto& p) { return p.id == id; });
  return it == room.players.end() ? nullptr : &*it;
}

}  // namespace general
