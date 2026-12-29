#include "server/server.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

#include "net/crypto.h"
#include "net/wire.h"

namespace general::server {

using asio::ip::tcp;
using net::encode;
using net::Kind;
namespace fs = std::filesystem;

namespace {

std::string readFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

// The key stays the same as long as the data folder does.
net::Identity loadIdentity(const std::string& folder) {
  if (folder.empty()) return net::makeIdentity();
  const auto key = fs::path(folder) / "key.pem", certificate = fs::path(folder) / "certificate.pem";
  net::Identity identity{readFile(key), readFile(certificate)};
  if (!identity.key.empty() && !identity.certificate.empty()) return identity;
  if (fs::exists(key) || fs::exists(certificate)) throw std::runtime_error("the server's key in " + folder + " cannot be read or is incomplete");
  identity = net::makeIdentity();
  {
    // Nobody else may read the key, not even for a moment.
    std::ofstream create(key, std::ios::binary);
  }
  fs::permissions(key, fs::perms::owner_read | fs::perms::owner_write);
  std::ofstream(key, std::ios::binary) << identity.key;
  std::ofstream(certificate, std::ios::binary) << identity.certificate;
  if (readFile(key) != identity.key || readFile(certificate) != identity.certificate) throw std::runtime_error("cannot write to " + folder);
  return identity;
}

std::string trimmed(std::string s) {
  s.erase(0, s.find_first_not_of(' '));
  s.erase(s.find_last_not_of(' ') + 1);
  return s;
}

}  // namespace

std::string addressKey(const asio::ip::address& address) {
  if (!address.is_v6()) return address.to_string();
  if (address.to_v6().is_v4_mapped()) return asio::ip::make_address_v4(asio::ip::v4_mapped, address.to_v6()).to_string();
  auto bytes = address.to_v6().to_bytes();
  std::fill(bytes.begin() + 8, bytes.end(), static_cast<unsigned char>(0));
  return asio::ip::address_v6(bytes).to_string() + "/64";
}

bool Server::Bucket::take(double perSecond, double most) {
  const auto now = Clock::now();
  level = std::min(most, level + perSecond * std::chrono::duration<double>(now - last).count());
  last = now;
  if (level < 1) return false;
  level -= 1;
  return true;
}

Server::Server(asio::io_context& io, Config config, ScriptLibrary library)
    : io_(io), config_(std::move(config)), library_(std::move(library)), timer_(io), pool_(static_cast<std::size_t>(std::max(1, config_.workers))) {
  if (!config_.dataFolder.empty()) {
    if (!fs::exists(config_.dataFolder)) {
      fs::create_directories(config_.dataFolder);
      fs::permissions(config_.dataFolder, fs::perms::owner_all);
    }
  }
  const auto identity = loadIdentity(config_.dataFolder);
  fingerprint_ = net::fingerprintOf(identity);
  tls_ = std::make_unique<asio::ssl::context>(net::serverContext(identity));

  // One socket each, because a shared one works differently on every system.
  std::string problem;
  bool taken = true;
  for (int attempt = 0; attempt < 20 && taken; ++attempt) {
    taken = false;
    port_ = config_.port;
    acceptors_.clear();
    for (const auto& protocol : {tcp::v6(), tcp::v4()}) {
      std::error_code e;
      tcp::acceptor acceptor(io_);
      acceptor.open(protocol, e);
      if (!e && protocol == tcp::v6()) acceptor.set_option(asio::ip::v6_only(true), e);
#ifndef _WIN32
      if (!e) acceptor.set_option(asio::socket_base::reuse_address(true), e);
#endif
      if (!e) acceptor.bind({protocol, port_}, e);
      if (!e) acceptor.listen(asio::socket_base::max_listen_connections, e);
      if (e) {
        problem = e.message();
        // Any port will do, but it has to be free for both.
        taken = config_.port == 0 && port_ != 0 && e == asio::error::address_in_use;
        if (taken) break;
        config_.log(std::string(protocol == tcp::v6() ? "IPv6" : "IPv4") + " is not available: " + problem);
        continue;
      }
      port_ = acceptor.local_endpoint().port();
      acceptors_.push_back(std::move(acceptor));
    }
  }
  if (acceptors_.empty()) throw std::runtime_error("cannot listen on port " + std::to_string(config_.port) + ": " + problem);
  loadRooms();
  for (auto& a : acceptors_) listen(a);
  tick();
}

Server::~Server() {
  pool_.stop();
  pool_.join();
}

void Server::compute(std::function<void()> work, std::function<void()> done) {
  asio::post(pool_, [this, work = std::move(work), done = std::move(done), keep = asio::make_work_guard(io_)] {
    try {
      work();
    } catch (const std::exception& e) {
      config_.log(std::string("a calculation failed: ") + e.what());
    }
    asio::post(io_, [this, done] {
      if (!stopping_) done();
    });
  });
}

void Server::loadRooms() {
  if (config_.dataFolder.empty()) return;
  for (const auto& entry : fs::directory_iterator(config_.dataFolder)) {
    const auto name = entry.path().filename().string();
    if (!name.starts_with("room-") || !name.ends_with(".save")) continue;
    try {
      auto room = Room::load(*this, readFile(entry.path()));
      if (room->fileName() != name) throw std::runtime_error("the file has a wrong name");
      rooms_[room->id()] = room;
    } catch (const std::exception& e) {
      // Kept, so that the operator can look into it.
      config_.log(name + " is ignored: " + e.what());
    }
  }
  if (!rooms_.empty()) config_.log(std::to_string(rooms_.size()) + " saved games are continued");
}

void Server::listen(tcp::acceptor& acceptor) {
  acceptor.async_accept([this, &acceptor](std::error_code e, tcp::socket socket) {
    if (stopping_) return;
    if (!e) {
      welcome(std::move(socket));
      return listen(acceptor);
    }
    if (e == asio::error::operation_aborted) return;
    // Too many open files, for example. Trying again at once would only keep the server busy.
    auto pause = std::make_shared<asio::steady_timer>(io_, Milliseconds(200));
    pause->async_wait([this, &acceptor, pause](std::error_code) {
      if (!stopping_) listen(acceptor);
    });
  });
}

void Server::welcome(tcp::socket socket) {
  std::error_code e;
  const auto remote = socket.remote_endpoint(e);
  if (e) return;
  const auto address = addressKey(remote.address());
  const auto same = std::count_if(visitors_.begin(), visitors_.end(), [&](const auto& v) { return v.second->address == address; });
  // Encryption costs time, so these get no explanation.
  if (static_cast<int>(visitors_.size()) >= config_.connections || same >= config_.connectionsPerAddress) return;

  auto guest = std::make_shared<Visitor>();
  guest->address = address;
  guest->messages.level = config_.messageBurst;
  guest->chat.level = config_.chatLines;
  guest->link = std::make_shared<net::Connection>(std::move(socket), *tls_, config_.connection);
  visitors_[guest->link.get()] = guest;
  const std::weak_ptr<Visitor> weak = guest;
  guest->link->onMessage = [this, weak](Kind kind, std::string_view content) {
    const auto g = weak.lock();
    if (!g || stopping_) return;
    if (!g->messages.take(config_.messagesPerSecond, config_.messageBurst)) return part(g, Reason::TooFast);
    try {
      handle(g, kind, content);
    } catch (const net::WireError& error) {
      config_.log(g->address + " sent a wrong message: " + error.what());
      part(g, Reason::Protocol);
    }
  };
  guest->link->onClosed = [this, link = guest->link.get()](const std::string&) {
    const auto it = visitors_.find(link);
    if (it == visitors_.end()) return;
    const auto g = it->second;
    visitors_.erase(it);
    if (g->room && !stopping_) g->room->lost(g->player, g->link);
  };
  guest->link->start(asio::ssl::stream_base::server);
}

void Server::part(const Guest& guest, Reason reason) {
  guest->link->send(encode(net::Closing{reason}));
  guest->link->finish();
}

void Server::refuse(const Guest& guest, Kind request, Reason reason) { guest->link->send(encode(net::Refused{request, reason})); }

bool Server::mayTry(const std::string& address) {
  const auto it = attempts_.find(address);
  if (it == attempts_.end()) return true;
  if (Clock::now() - it->second.since >= std::chrono::minutes(1)) {
    attempts_.erase(it);
    return true;
  }
  return it->second.count < config_.attemptsPerMinute;
}

std::shared_ptr<Room> Server::findRoom(std::uint32_t id) const {
  const auto it = rooms_.find(id);
  return it == rooms_.end() || it->second->isClosed() ? nullptr : it->second;
}

void Server::handle(const Guest& g, Kind kind, std::string_view content) {
  if (!g->greeted) {
    if (kind != Kind::Hello) throw net::WireError("no greeting");
    // Only the version is certain to be the same in all versions.
    net::In in(content);
    int version = 0;
    net::number(in, version, 0, 0xffff);
    net::Welcome welcome;
    welcome.name = config_.name;
    welcome.message = config_.message;
    welcome.scripts = library_.players();
    if (welcome.scripts.size() > static_cast<std::size_t>(net::kMostScripts)) welcome.scripts.resize(net::kMostScripts);
    g->link->send(encode(welcome));
    if (version != net::kProtocolVersion) return part(g, Reason::WrongVersion);
    (void)net::decode<net::Hello>(content);
    g->greeted = true;
    return;
  }

  const auto& room = g->room;
  const auto answer = [&](std::optional<Reason> reason) {
    if (reason) refuse(g, kind, *reason);
  };
  switch (kind) {
    case Kind::ListRooms: {
      (void)net::decode<net::ListRooms>(content);
      net::RoomList list;
      for (const auto& [id, r] : rooms_)
        if (!r->isClosed() && static_cast<int>(list.rooms.size()) < net::kMostRooms) list.rooms.push_back(r->info());
      g->link->send(encode(list));
      return;
    }
    case Kind::CreateRoom: return create(g, net::decode<net::CreateRoom>(content));
    case Kind::JoinRoom: return join(g, net::decode<net::JoinRoom>(content));
    case Kind::Rejoin: return rejoin(g, net::decode<net::Rejoin>(content));
    default: break;
  }

  // The rest is about the visitor's room. It may have closed while the message was on its way.
  const bool inside = room && !room->isClosed();
  switch (kind) {
    case Kind::LeaveRoom:
      (void)net::decode<net::LeaveRoom>(content);
      if (inside) room->leave(g->player);
      g->room.reset();
      g->player = 0;
      return;
    case Kind::Ready: {
      const auto m = net::decode<net::Ready>(content);
      if (inside) room->ready(g->player, m.ready);
      return;
    }
    case Kind::SetOptions: {
      const auto m = net::decode<net::SetOptions>(content);
      return answer(inside ? room->setOptions(g->player, m.options) : Reason::NoSuchRoom);
    }
    case Kind::StartGame:
      (void)net::decode<net::StartGame>(content);
      answer(inside ? room->start(g->player) : Reason::NoSuchRoom);
      if (inside) config_.log("room " + std::to_string(room->id()) + ": the game starts");
      return;
    case Kind::RemovePlayer: {
      const auto m = net::decode<net::RemovePlayer>(content);
      return answer(inside ? room->remove(g->player, m.player) : Reason::NoSuchRoom);
    }
    case Kind::SetTurnLength: {
      const auto m = net::decode<net::SetTurnLength>(content);
      return answer(inside ? room->setTurnLength(g->player, m.minutes) : Reason::NoSuchRoom);
    }
    case Kind::EndGame:
      (void)net::decode<net::EndGame>(content);
      return answer(inside ? room->endGame(g->player) : Reason::NoSuchRoom);
    case Kind::Orders: {
      auto m = net::decode<net::Orders>(content);
      if (inside) room->orders(g->player, std::move(m));
      return;
    }
    case Kind::EndTurn: {
      const auto m = net::decode<net::EndTurn>(content);
      if (inside) room->endTurn(g->player, m.year, m.finished);
      return;
    }
    case Kind::Pass: {
      const auto m = net::decode<net::Pass>(content);
      if (inside) room->pass(g->player, m.year);
      return;
    }
    case Kind::Chat: {
      const auto m = net::decode<net::Chat>(content);
      if (m.text.empty() || net::letters(m.text) > net::kChatLetters) throw net::WireError("a chat line has a wrong length");
      if (!inside) return;
      const double seconds = std::chrono::duration<double>(config_.chatTime).count();
      if (!g->chat.take(config_.chatLines / seconds, config_.chatLines)) return refuse(g, kind, Reason::TooFast);
      room->chat(g->player, m.text);
      return;
    }
    case Kind::RequestView:
      (void)net::decode<net::RequestView>(content);
      if (inside) room->sendView(g->player);
      return;
    default: throw net::WireError("unknown message");
  }
}

void Server::create(const Guest& g, const net::CreateRoom& request) {
  const auto nickname = trimmed(request.nickname);
  if (g->room || g->joining) return refuse(g, Kind::CreateRoom, Reason::NotAllowed);
  if (nickname.empty() || net::letters(nickname) > net::kNicknameLetters) return refuse(g, Kind::CreateRoom, Reason::BadName);
  if (!request.options.valid() || !library_.offers(request.options.script)) return refuse(g, Kind::CreateRoom, Reason::BadOptions);
  const auto same = std::count_if(rooms_.begin(), rooms_.end(), [&](const auto& r) { return r.second->address() == g->address; });
  if (static_cast<int>(rooms_.size()) >= config_.rooms || same >= config_.roomsPerAddress) return refuse(g, Kind::CreateRoom, Reason::TooManyRooms);

  const auto open = [this, g, nickname, options = request.options](const std::string& hash) {
    g->joining = false;
    if (!g->link->isOpen()) return;
    std::uint32_t id = 0;
    while (id == 0 || rooms_.contains(id)) id = std::random_device{}();
    auto room = std::make_shared<Room>(*this, id, options, hash, g->address);
    room->join(g->link, nickname, g->player);
    g->room = room;
    rooms_[id] = room;
    config_.log("room " + std::to_string(id) + " created by " + g->address);
  };
  if (request.password.empty()) return open("");
  g->joining = true;
  auto hash = std::make_shared<std::string>();
  compute([hash, password = request.password] { *hash = net::hashPassword(password); }, [hash, open] { open(*hash); });
}

void Server::join(const Guest& g, const net::JoinRoom& request) {
  const auto nickname = trimmed(request.nickname);
  const auto room = findRoom(request.room);
  if (g->room || g->joining) return refuse(g, Kind::JoinRoom, Reason::NotAllowed);
  if (nickname.empty() || net::letters(nickname) > net::kNicknameLetters) return refuse(g, Kind::JoinRoom, Reason::BadName);
  if (!room) return refuse(g, Kind::JoinRoom, Reason::NoSuchRoom);

  const auto enter = [this, g, nickname, room] {
    g->joining = false;
    if (!g->link->isOpen()) return;
    if (room->isClosed()) return refuse(g, Kind::JoinRoom, Reason::NoSuchRoom);
    if (const auto reason = room->join(g->link, nickname, g->player)) return refuse(g, Kind::JoinRoom, *reason);
    g->room = room;
  };
  if (room->passwordHash().empty()) return enter();
  if (!mayTry(g->address)) return refuse(g, Kind::JoinRoom, Reason::TooManyAttempts);
  // Counted before the slow check, or many connections could guess at the same time.
  ++attempts_[g->address].count;
  g->joining = true;
  auto right = std::make_shared<bool>(false);
  compute([right, password = request.password, hash = room->passwordHash()] { *right = net::checkPassword(password, hash); }, [this, right, enter, g] {
    if (!*right) {
      g->joining = false;
      return refuse(g, Kind::JoinRoom, Reason::WrongPassword);
    }
    if (const auto it = attempts_.find(g->address); it != attempts_.end() && it->second.count > 0) --it->second.count;
    enter();
  });
}

void Server::rejoin(const Guest& g, const net::Rejoin& request) {
  if (g->room || g->joining) return refuse(g, Kind::Rejoin, Reason::NotAllowed);
  const auto room = findRoom(request.room);
  if (!room) return refuse(g, Kind::Rejoin, Reason::NoSuchRoom);
  if (!mayTry(g->address)) return refuse(g, Kind::Rejoin, Reason::TooManyAttempts);
  if (const auto reason = room->rejoin(g->link, request.token, g->player)) {
    ++attempts_[g->address].count;
    return refuse(g, Kind::Rejoin, *reason);
  }
  g->room = room;
}

void Server::tick() {
  const auto now = Clock::now();
  for (const auto& [link, g] : std::map(visitors_))
    if (!g->greeted && now - g->since > config_.connection.handshake) g->link->close("no greeting");
  for (const auto& [id, room] : std::map(rooms_)) {
    room->tick();
    if (room->isClosed()) {
      config_.log("room " + std::to_string(id) + " closed");
      rooms_.erase(id);
    }
  }
  std::erase_if(attempts_, [&](const auto& a) { return now - a.second.since >= std::chrono::minutes(1); });
  timer_.expires_after(config_.tick);
  timer_.async_wait([this](std::error_code e) {
    if (!e && !stopping_) tick();
  });
}

void Server::stop() {
  if (stopping_) return;
  std::error_code ignored;
  for (auto& a : acceptors_) a.close(ignored);
  timer_.cancel();
  for (const auto& [id, room] : rooms_) {
    room->write();
    room->close(Reason::Restart);
  }
  for (const auto& [link, g] : std::map(visitors_))
    if (g->link->isOpen()) part(g, Reason::Restart);
    else g->link->finish();
  stopping_ = true;
}

}  // namespace general::server
