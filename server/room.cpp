#include "server/room.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

#include "engine/game.h"
#include "engine/save.h"
#include "net/crypto.h"
#include "net/wire.h"

namespace general::server {

using net::encode;
using net::Phase;

namespace {

std::int64_t now() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

// "a" and "A" would be confused in a list.
std::string folded(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

// During their turn, a human's soldiers at home wait without a post (client/core/orders.h).
void gather(GameState& state, int country) { apply(state, country, {OrderType::SetTroops, {country, 0, 0, 0}}); }

ScriptLimits limits(const Config& config) {
  ScriptLimits l;
  l.seconds = config.scriptSeconds;
  return l;
}

}  // namespace

net::World prepareGame(const net::RoomOptions& options, int players, std::uint32_t seed, std::vector<int>& countries) {
  std::mt19937 random(seed);
  const auto below = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
  GameSetup setup;
  setup.width = options.width;
  setup.round = options.round;
  setup.rules.dieAfterMove = options.dieAfterMove;
  setup.rules.populationToWinner = options.populationToWinner;
  const int n = std::max({options.randomCount ? 10 + below(11) : options.countries, players, 2});
  for (int i = 0; i < n; ++i) setup.players.push_back({std::string("#") + kCountryNames[i], Controller::Computer, options.script});
  net::World world;
  auto& s = world.state;
  // Up to ten maps until every country has three neighbours; else the last one. 0x5203bc
  for (int attempt = 0; attempt < (options.threeNeighbours ? 10 : 1); ++attempt) {
    setup.seed = static_cast<std::uint32_t>(random());
    s = newGame(setup);
    bool good = true;
    for (int c = 1; c <= n; ++c) good = good && s.country(c).neighbours() >= 3;
    if (good) break;
  }

  // The limits of 0x5179d0, under which the conditions would leave too little choice.
  bool notInCorner = options.notInCorner && !options.round && n - players >= 5;
  bool notNeighbours = options.notNeighbours && n >= (notInCorner ? 15 : 10);
  const int last = s.map.width - 1;
  const int corners[] = {s.map.at(0, 0), s.map.at(last, 0), s.map.at(0, last), s.map.at(last, last)};
  countries.clear();
  for (int attempt = 1; static_cast<int>(countries.size()) < players; ++attempt) {
    // The original would search for ever if there are too many players for the conditions.
    if (attempt % 1000 == 0) {
      countries.clear();
      if (attempt == 20'000) notNeighbours = false;
      if (attempt == 40'000) notInCorner = false;
    }
    const int c = below(n) + 1;
    if (std::find(countries.begin(), countries.end(), c) != countries.end()) continue;
    if (notInCorner && std::find(std::begin(corners), std::end(corners), c) != std::end(corners)) continue;
    if (notNeighbours && std::any_of(countries.begin(), countries.end(), [&](int k) { return s.relation(c, k).neighbour; })) continue;
    countries.push_back(c);
  }
  for (int c : countries) {
    s.country(c).controller = Controller::Human;
    s.country(c).script.clear();
  }
  s.startedWithHumans = true;
  return world;
}

Room::Room(House& house, std::uint32_t id, net::RoomOptions options, std::string passwordHash, std::string address)
    : house_(house), id_(id), options_(std::move(options)), passwordHash_(std::move(passwordHash)), address_(std::move(address)) {}

net::RoomInfo Room::info() const {
  net::RoomInfo r;
  r.room = id_;
  r.name = options_.name;
  r.phase = phase_;
  r.password = !passwordHash_.empty();
  // While a worker has the world, what is left here is the copy from before.
  r.year = phase_ == Phase::Waiting ? 1 : world_.state.year;
  r.players = static_cast<int>(players_.size());
  r.places = phase_ == Phase::Waiting ? options_.players : std::max(1, r.players);
  r.width = options_.width;
  r.countries = phase_ == Phase::Waiting ? (options_.randomCount ? 0 : options_.countries) : world_.state.countryCount;
  r.minutes = options_.minutes;
  return r;
}

Room::Player* Room::find(int player) {
  const auto it = std::find_if(players_.begin(), players_.end(), [&](const auto& p) { return p.id == player; });
  return it == players_.end() ? nullptr : &*it;
}

Room::Player* Room::playing(int player) {
  auto* p = find(player);
  return p != nullptr && phase_ == Phase::Playing && p->country != 0 && world_.state.country(p->country).alive ? p : nullptr;
}

void Room::toAll(const std::string& frame) {
  for (auto& p : players_)
    if (p.link) p.link->send(frame);
}

void Room::sendState() {
  net::RoomState s;
  s.options = options_;
  s.phase = phase_;
  s.host = host_;
  for (const auto& to : players_) {
    if (!to.link) continue;
    s.players.clear();
    for (const auto& p : players_) {
      // As in the original, a fallen player's country is no secret any more.
      const bool known = showsCountries() || p.id == to.id || (p.country != 0 && !world_.state.country(p.country).alive);
      s.players.push_back({p.id, known ? p.country : 0, p.name, p.ready, p.link != nullptr});
    }
    to.link->send(encode(s));
  }
}

int Room::secondsLeft() const {
  if (!deadline_) return 0;
  const auto left = *deadline_ - (pausedAt_ ? *pausedAt_ : Clock::now());
  return static_cast<int>(std::clamp<long long>(std::chrono::ceil<std::chrono::seconds>(left).count(), 0, 0xffff));
}

void Room::sendTurn() {
  if (phase_ != Phase::Playing) return;
  net::TurnState t;
  t.year = world_.state.year;
  t.limited = deadline_.has_value();
  t.paused = pausedAt_.has_value();
  t.processing = processing_;
  t.seconds = secondsLeft();
  for (const auto& p : players_)
    if (p.finished) t.finished.push_back(p.id);
  toAll(encode(t));
}

void Room::sendTo(Player& p) {
  if (!p.link || phase_ == Phase::Waiting) return;
  auto view = net::makeView(world_, p.country, showsCountries());
  view.lastOrder = p.lastOrder;
  p.link->send(encode(view));
  if (phase_ == Phase::Over) p.link->send(encode(net::GameOver{stopped_, world_.state}));
}

std::string Room::joined(Player& p) {
  const auto token = net::randomBytes(net::kTokenBytes);
  p.tokenHash = net::sha256(token);
  return encode(net::Joined{id_, p.id, token});
}

std::optional<Reason> Room::join(const Link& link, const std::string& nickname, int& player) {
  if (phase_ != Phase::Waiting || starting_) return Reason::AlreadyStarted;
  if (static_cast<int>(players_.size()) >= options_.players) return Reason::RoomFull;
  for (const auto& p : players_)
    if (folded(p.name) == folded(nickname)) return Reason::NameTaken;
  Player p;
  p.id = nextPlayer_++;
  p.name = nickname;
  p.link = link;
  link->send(joined(p));
  player = p.id;
  if (players_.empty()) host_ = p.id;
  players_.push_back(std::move(p));
  sendState();
  return {};
}

std::optional<Reason> Room::rejoin(const Link& link, const std::string& token, int& player) {
  const auto hash = net::sha256(token);
  for (auto& p : players_) {
    if (!net::sameSecret(p.tokenHash, hash)) continue;
    if (p.link) {
      p.link->send(encode(net::Closing{Reason::Replaced}));
      p.link->finish();
    }
    p.link = link;
    p.missed = false;
    player = p.id;
    link->send(encode(net::Joined{id_, p.id, token}));
    lastSeen_ = now();
    sendState();
    whenFree([this, id = p.id] {
      if (auto* back = find(id)) sendTo(*back);
      check();
      sendTurn();
    });
    return {};
  }
  return Reason::UnknownToken;
}

void Room::drop(int player) {
  const auto it = std::find_if(players_.begin(), players_.end(), [&](const auto& p) { return p.id == player; });
  if (it == players_.end()) return;
  if (phase_ == Phase::Playing && it->country != 0) {
    whenFree([this, country = it->country] {
      auto& c = world_.state.country(country);
      c.controller = Controller::Computer;
      c.script = options_.script;
      finishTurn(world_.state, country);
    });
  }
  players_.erase(it);
  if (host_ == player) {
    // Whoever has been here longest, but rather somebody who is connected.
    const auto next = std::find_if(players_.begin(), players_.end(), [](const auto& p) { return p.link != nullptr; });
    host_ = next != players_.end() ? next->id : players_.empty() ? 0 : players_.front().id;
  }
  if (players_.empty()) emptySince_ = Clock::now();
}

void Room::leave(int player) {
  auto* p = find(player);
  if (p == nullptr) return;
  if (playing(player) != nullptr) {
    // The country waits for its player, but the others do not.
    p->link.reset();
    p->lostAt = Clock::now();
    p->missed = true;
    whenFree([this] { check(); });
  } else {
    drop(player);
  }
  sendState();
  sendTurn();
}

void Room::lost(int player, const Link& link) {
  auto* p = find(player);
  if (p == nullptr || p->link != link) return;
  p->link.reset();
  p->lostAt = Clock::now();
  p->ready = false;
  lastSeen_ = now();
  if (std::none_of(players_.begin(), players_.end(), [](const auto& q) { return q.link != nullptr; })) emptySince_ = Clock::now();
  sendState();
}

void Room::ready(int player, bool ready) {
  auto* p = find(player);
  if (p == nullptr || phase_ != Phase::Waiting || starting_) return;
  p->ready = ready;
  sendState();
}

std::optional<Reason> Room::setOptions(int player, const net::RoomOptions& options) {
  if (!isHost(player)) return Reason::NotAllowed;
  if (phase_ != Phase::Waiting || starting_) return Reason::AlreadyStarted;
  if (!options.valid() || !house_.library().offers(options.script) || options.players < static_cast<int>(players_.size())) return Reason::BadOptions;
  if (options == options_) return {};
  options_ = options;
  // Everybody agreed to something else.
  for (auto& p : players_) p.ready = false;
  sendState();
  return {};
}

std::optional<Reason> Room::start(int player) {
  if (!isHost(player)) return Reason::NotAllowed;
  if (phase_ != Phase::Waiting || starting_) return Reason::AlreadyStarted;
  for (const auto& p : players_)
    if (!p.link || (!p.ready && p.id != host_)) return Reason::NotReady;
  starting_ = true;
  // Ten large maps can take seconds.
  auto countries = std::make_shared<std::vector<int>>();
  work([countries, options = options_, players = static_cast<int>(players_.size())](net::World& world) {
    world = prepareGame(options, players, std::random_device{}(), *countries);
  }, [this, countries] {
    starting_ = false;
    if (players_.empty() || countries->empty()) return;
    auto& s = world_.state;
    for (std::size_t i = 0; i < countries->size(); ++i) {
      auto& c = s.country((*countries)[i]);
      if (i < players_.size()) {
        players_[i].country = (*countries)[i];
        c.ruler = players_[i].name;
        gather(s, (*countries)[i]);
      } else {
        // Somebody has left in the meantime.
        c.controller = Controller::Computer;
        c.script = options_.script;
      }
    }
    phase_ = Phase::Playing;
    lastSeen_ = now();
    beginYear();
  });
  return {};
}

std::optional<Reason> Room::remove(int player, int other) {
  auto* p = find(other);
  if (!isHost(player) || player == other || p == nullptr) return Reason::NotAllowed;
  const auto link = p->link;
  drop(other);
  if (link) {
    link->send(encode(net::Closing{Reason::Removed}));
    link->finish();
  }
  whenFree([this] { check(); });
  sendState();
  sendTurn();
  return {};
}

std::optional<Reason> Room::setTurnLength(int player, int minutes) {
  if (!isHost(player)) return Reason::NotAllowed;
  options_.minutes = minutes;
  if (phase_ == Phase::Playing) {
    deadline_.reset();
    if (minutes > 0) deadline_ = (pausedAt_ ? *pausedAt_ : Clock::now()) + minutes * house_.config().minute;
  }
  sendState();
  sendTurn();
  return {};
}

std::optional<Reason> Room::endGame(int player) {
  if (!isHost(player)) return Reason::NotAllowed;
  if (phase_ != Phase::Playing) return Reason::NotAllowed;
  whenFree([this] {
    if (phase_ != Phase::Playing) return;
    stopped_ = true;
    finishGame();
  });
  return {};
}

void Room::orders(int player, net::Orders orders) {
  whenFree([this, player, orders = std::move(orders)] {
    auto* p = playing(player);
    if (p == nullptr || !p->link) return;
    if (orders.year == world_.state.year && !p->finished) {
      auto number = orders.first;
      for (const auto& c : orders.commands) {
        // Repeated ones after a lost connection are skipped. So is everything after a gap.
        if (number == p->lastOrder + 1) {
          execute(world_.state, p->country, c);
          p->lastOrder = number;
        }
        ++number;
      }
    }
    p->link->send(encode(net::OrdersDone{p->lastOrder, net::ownChecksum(world_.state, p->country)}));
  });
}

void Room::endTurn(int player, int year, bool finished) {
  whenFree([this, player, year, finished] {
    auto* p = playing(player);
    if (p == nullptr || year != world_.state.year || p->finished == finished) return;
    p->finished = finished;
    check();
    sendTurn();
  });
}

void Room::pass(int player, int year) {
  whenFree([this, player, year] {
    auto* p = playing(player);
    if (p == nullptr || year != world_.state.year || p->finished) return;
    work([country = p->country, script = options_.script, this](net::World& world) {
      auto& c = world.state.country(country);
      c.script = script;
      playTurn(world.state, country, house_.library(), limits(house_.config()));
      c.script.clear();
    }, [this, player] {
      auto* back = playing(player);
      if (back == nullptr) return;
      back->finished = true;
      sendTo(*back);
      check();
      sendTurn();
    });
  });
}

void Room::chat(int player, const std::string& text) {
  if (const auto* p = find(player)) toAll(encode(net::ChatLine{p->id, p->name, text}));
}

void Room::sendView(int player) {
  whenFree([this, player] {
    if (auto* p = find(player)) sendTo(*p);
  });
}

void Room::whenFree(std::function<void()> action) {
  if (busy_) waiting_.push_back(std::move(action));
  else action();
}

void Room::work(std::function<void(net::World&)> job, std::function<void()> then) {
  busy_ = true;
  auto world = std::make_shared<net::World>(world_);
  house_.compute([world, job = std::move(job)] { job(*world); }, [self = shared_from_this(), world, then = std::move(then)] {
    self->world_ = std::move(*world);
    self->busy_ = false;
    then();
    // One of them may start more work, so the rest has to wait again.
    auto waiting = std::exchange(self->waiting_, {});
    for (auto& action : waiting) self->whenFree(std::move(action));
  });
}

void Room::beginYear() {
  processing_ = false;
  for (auto& p : players_) p.finished = false;
  deadline_.reset();
  if (options_.minutes > 0) deadline_ = Clock::now() + options_.minutes * house_.config().minute;
  if (pausedAt_) pausedAt_ = Clock::now();
  write();
  sendState();  // somebody may have fallen
  for (auto& p : players_) sendTo(p);
  sendTurn();
}

void Room::check() {
  if (phase_ != Phase::Playing || busy_ || closed_) return;
  const auto time = Clock::now();
  bool somebody = false, living = false, everybody = true;
  for (const auto& p : players_) {
    if (playing(p.id) == nullptr) continue;
    living = true;
    somebody |= p.link != nullptr;
    everybody = everybody && (p.finished || (!p.link && (p.missed || time - p.lostAt >= house_.config().grace)));
  }
  // Without anybody at home the game waits, and the clock with it.
  if (living && !somebody) {
    if (!pausedAt_) pausedAt_ = time, sendTurn();
    return;
  }
  if (pausedAt_) {
    if (deadline_) *deadline_ += time - *pausedAt_;
    pausedAt_.reset();
    sendTurn();
  }
  if (everybody || (deadline_ && time >= *deadline_)) process();
}

void Room::process() {
  std::vector<int> absent;
  for (auto& p : players_) {
    if (playing(p.id) == nullptr || p.finished || p.link) continue;
    p.missed = true;
    absent.push_back(p.country);
  }
  processing_ = true;
  sendTurn();
  work([absent, script = options_.script, this](net::World& world) {
    auto& s = world.state;
    const auto l = limits(house_.config());
    for (int c : absent) {
      s.country(c).script = script;
      playTurn(s, c, house_.library(), l);
      s.country(c).script.clear();
    }
    const auto humans = [&](auto each) {
      for (int c = 1; c <= s.countryCount; ++c)
        if (s.country(c).alive && s.country(c).controller == Controller::Human) each(c);
    };
    humans([&](int c) { finishTurn(s, c); });
    beginComputerTurns(s);
    playComputerTurns(s, house_.library(), l);
    world.rememberYear();
    world.events = processYear(s);
    if (s.outcome == Outcome::Running) humans([&](int c) { gather(s, c); });
  }, [this] {
    if (world_.state.outcome != Outcome::Running) finishGame();
    else beginYear();
  });
}

void Room::finishGame() {
  phase_ = Phase::Over;
  processing_ = false;
  deadline_.reset();
  pausedAt_.reset();
  sendState();
  for (auto& p : players_) sendTo(p);
  erase();
  emptySince_ = Clock::now();
}

void Room::tick() {
  if (closed_) return;
  const auto time = Clock::now();
  const auto& config = house_.config();
  const bool connected = std::any_of(players_.begin(), players_.end(), [](const auto& p) { return p.link != nullptr; });
  if (phase_ == Phase::Waiting) {
    const auto gone = std::find_if(players_.begin(), players_.end(), [&](const auto& p) { return !p.link && time - p.lostAt >= config.grace; });
    if (gone != players_.end()) {
      drop(gone->id);
      sendState();
    }
  }
  if (players_.empty() || (phase_ == Phase::Over && !connected && time - emptySince_ > config.emptyRoom)) return close(Reason::RoomClosed);
  if (connected) lastSeen_ = now();
  else if (phase_ == Phase::Playing && !busy_ && now() - lastSeen_ > config.abandoned.count()) {
    erase();
    return close(Reason::RoomClosed);
  }
  if (const auto* host = find(host_); connected && host != nullptr && !host->link && time - host->lostAt >= config.hostAbsence) {
    host_ = std::find_if(players_.begin(), players_.end(), [](const auto& p) { return p.link != nullptr; })->id;
    sendState();
  }
  check();
}

void Room::close(Reason reason) {
  if (closed_) return;
  closed_ = true;
  for (auto& p : players_) {
    if (!p.link) continue;
    p.link->send(encode(net::Closing{reason}));
    p.link->finish();
  }
  players_.clear();
  if (phase_ == Phase::Playing && reason != Reason::Restart) erase();
}

// --- Saving ---

namespace {

constexpr char kMagic[] = "GNRR";
constexpr int kVersion = 3;

}  // namespace

std::string Room::save() const {
  if (phase_ != Phase::Playing) return {};
  net::Out out;
  const auto large = [&](const std::string& s) {
    out.raw(static_cast<std::uint32_t>(s.size()), 4);
    out.data += s;
  };
  out.raw(id_, 4);
  // The options as in a message.
  net::SetOptions options{options_};
  large(encode(options).substr(5));
  out.bytes(passwordHash_, 100);
  out.raw(static_cast<std::uint32_t>(host_), 4);
  out.raw(static_cast<std::uint32_t>(nextPlayer_), 4);
  out.raw(static_cast<std::uint32_t>(lastSeen_), 4);
  out.raw(static_cast<std::uint32_t>(static_cast<std::uint64_t>(lastSeen_) >> 32), 4);
  out.raw(static_cast<std::uint32_t>(players_.size()), 1);
  for (const auto& p : players_) {
    out.raw(static_cast<std::uint32_t>(p.id), 4);
    out.text(p.name, net::kLongestNickname);
    out.raw(static_cast<std::uint32_t>(p.country), 1);
    out.bytes(p.tokenHash, 32);
    out.raw(p.lastOrder, 4);
  }
  large(saveGame(world_.state));
  net::saveYear(out, world_);
  std::string file(kMagic, 4);
  net::Out header;
  header.raw(kVersion, 4);
  header.raw(crc32(out.data.data(), out.data.size()), 4);
  return file + header.data + out.data;
}

std::shared_ptr<Room> Room::load(House& house, const std::string& data) {
  if (data.size() < 12 || data.compare(0, 4, kMagic) != 0) throw SaveError("this is not a saved room");
  net::In header(std::string_view(data).substr(4, 8));
  if (header.raw(4) != kVersion) throw SaveError("the room was saved by a different version of the server");
  if (header.raw(4) != crc32(data.data() + 12, data.size() - 12)) throw SaveError("the saved room is damaged");
  net::In in(std::string_view(data).substr(12));
  const auto large = [&] {
    std::string s;
    const std::size_t n = in.raw(4);
    in.exactly(s, n);
    return s;
  };
  const auto id = in.raw(4);
  const auto options = net::decode<net::SetOptions>(large()).options;
  std::string password;
  in.bytes(password, 100);
  auto room = std::make_shared<Room>(house, id, options, password, "");
  room->host_ = static_cast<int>(in.raw(4));
  room->nextPlayer_ = static_cast<int>(in.raw(4));
  const std::uint64_t low = in.raw(4), high = in.raw(4);
  room->lastSeen_ = static_cast<std::int64_t>(low | high << 32);
  const int players = static_cast<int>(in.raw(1));
  const auto time = Clock::now();
  for (int i = 0; i < players; ++i) {
    Player p;
    p.id = static_cast<int>(in.raw(4));
    in.text(p.name, net::kLongestNickname);
    p.country = static_cast<int>(in.raw(1));
    in.bytes(p.tokenHash, 32);
    p.lastOrder = in.raw(4);
    p.lostAt = time;
    room->players_.push_back(std::move(p));
  }
  room->world_.state = loadGame(large());
  net::loadYear(in, room->world_);
  in.end();
  for (const auto& p : room->players_)
    if (p.country < 1 || p.country > room->world_.state.countryCount) throw SaveError("the saved room contradicts itself");
  room->phase_ = Phase::Playing;
  if (options.minutes > 0) room->deadline_ = time + options.minutes * house.config().minute;
  room->pausedAt_ = time;
  return room;
}

std::string Room::fileName() const { return "room-" + std::to_string(id_) + ".save"; }

void Room::write() const {
  const auto& config = house_.config();
  if (config.dataFolder.empty() || closed_) return;
  try {
    const auto data = save();
    if (data.empty()) return;
    const auto target = std::filesystem::path(config.dataFolder) / fileName();
    auto temporary = target;
    temporary += ".tmp";
    {
      std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
      out.write(data.data(), static_cast<std::streamsize>(data.size()));
      out.close();
      if (!out) throw SaveError("no space?");
    }
    std::filesystem::rename(temporary, target);
  } catch (const std::exception& e) {
    config.log("room " + std::to_string(id_) + " could not be saved: " + e.what());
  }
}

void Room::erase() const {
  if (house_.config().dataFolder.empty()) return;
  std::error_code ignored;
  std::filesystem::remove(std::filesystem::path(house_.config().dataFolder) / fileName(), ignored);
}

}  // namespace general::server
