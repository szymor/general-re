#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <future>
#include <random>
#include <set>
#include <thread>

#include "client/core/network.h"
#include "client/core/report.h"
#include "engine/battle.h"
#include "engine/economy.h"
#include "engine/save.h"
#include "net/wire.h"
#include "server/server.h"

using namespace general;
using namespace std::chrono_literals;
using net::Phase;
using net::Reason;
using server::Config;
using Stage = NetworkClient::Stage;
using Change = NetworkClient::Change;

namespace {

Config quickConfig() {
  Config c;
  c.port = 0;
  c.tick = 5ms;
  c.connectionsPerAddress = 100;
  c.roomsPerAddress = 100;
  c.workers = 2;
  c.log = [](const std::string&) {};
  return c;
}

// A server in its own thread, as in reality.
class TestServer {
public:
  explicit TestServer(Config config = quickConfig()) : server_(std::make_unique<server::Server>(io_, std::move(config), ScriptLibrary())) {
    port = server_->port();
    thread_ = std::thread([this] { io_.run(); });
  }
  ~TestServer() { stop(); }

  void stop() {
    if (!thread_.joinable()) return;
    asio::post(io_, [this] { server_->stop(); });
    thread_.join();
    server_.reset();
  }
  // As if the process had been killed.
  void crash() {
    io_.stop();
    thread_.join();
    server_.reset();
  }
  template <class F> auto ask(F f) {
    std::promise<decltype(f(*server_))> result;
    asio::post(io_, [&] { result.set_value(f(*server_)); });
    return result.get_future().get();
  }
  net::World world() {
    return ask([](auto& s) { return s.rooms().begin()->second->world(); });
  }

  std::uint16_t port;

private:
  asio::io_context io_;
  std::unique_ptr<server::Server> server_;
  std::thread thread_;
};

class Clients {
public:
  // Runs all clients until the condition holds.
  template <class F> bool until(F condition, std::chrono::milliseconds limit = 10s) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!condition()) {
      if (std::chrono::steady_clock::now() > end) return false;
      for (auto& c : all) c->process();
      std::this_thread::sleep_for(1ms);
    }
    return true;
  }
  void run(std::chrono::milliseconds time) {
    until([] { return false; }, time);
  }
  NetworkClient& add() {
    all.push_back(std::make_unique<NetworkClient>());
    return *all.back();
  }
  NetworkClient& connect(std::uint16_t port, const std::string& host = "127.0.0.1") {
    auto& c = add();
    c.connect({host, port, ""}, "");
    EXPECT_TRUE(until([&] { return c.stage() == Stage::Lobby; })) << c.error;
    return c;
  }
  std::vector<std::unique_ptr<NetworkClient>> all;
};

net::RoomOptions roomOptions(int players = 3) {
  net::RoomOptions o;
  o.name = "Test";
  o.players = players;
  o.countries = 6;
  o.width = 60;
  o.minutes = 0;
  o.script = "standard";
  return o;
}

// Creates a room, lets everybody join and starts the game.
void startGame(Clients& clients, TestServer& server, int players, net::RoomOptions options, const std::vector<std::uint16_t>& ports = {}) {
  for (int i = 0; i < players; ++i) clients.connect(ports.empty() ? server.port : ports[static_cast<std::size_t>(i)]);
  auto& host = *clients.all[0];
  host.createRoom("P0", options, "");
  ASSERT_TRUE(clients.until([&] { return host.stage() == Stage::Waiting; }));
  for (int i = 1; i < players; ++i) {
    auto& c = *clients.all[static_cast<std::size_t>(i)];
    c.join(host.ticket()->room, "P" + std::to_string(i), "");
    ASSERT_TRUE(clients.until([&] { return c.stage() == Stage::Waiting; }));
    c.setReady(true);
  }
  ASSERT_TRUE(clients.until([&] {
    return static_cast<int>(host.room.players.size()) == players &&
           std::all_of(host.room.players.begin(), host.room.players.end(), [&](const auto& p) { return p.ready || p.id == host.me; });
  }));
  host.start();
  ASSERT_TRUE(clients.until([&] {
    return std::all_of(clients.all.begin(), clients.all.end(), [](const auto& c) { return c->stage() == Stage::Playing && c->session; });
  }));
}

// A simple way to play that uses every kind of order and only what a player can see.
void playSimply(const Player& p) {
  auto& s = p.state;
  const int me = p.country;
  const auto& c = s.country(me);
  if (!c.alive) return;
  p.give({OrderType::Sow, {sowable(c)}});
  p.give({OrderType::SellGrain, {c.grain / 3}});
  if (s.year % 7 == 0) p.give({OrderType::BuyGrain, {1}});
  p.give({OrderType::RecruitScientists, {std::min({c.peasants / 40, c.money / kRecruitCost, 5})}});
  p.give({OrderType::RecruitSoldiers, {std::min({c.peasants / 10, c.money / kRecruitCost / 2, 20})}});
  for (int k = 0; k < kSciences; ++k) p.give({OrderType::SetScientists, {k, 0}});
  p.give({OrderType::SetScientists, {s.year % kSciences, c.idleScientists}});
  if (s.year % 5 == 0) p.give({OrderType::DismissScientists, {c.idleScientists}});
  for (int skill : {20, 10, 1})
    if (s.generalCount(me) < 2) p.give({OrderType::HireGeneral, {20, skill, 1, 1}});
  int target = 0;
  for (int j = 1; j <= s.countryCount && target == 0; ++j)
    if (j != me && s.relation(me, j).neighbour) target = j;
  int number = 0;
  for (int i = 0; i < kGeneralsPerCountry; ++i) {
    const int slot = generalSlot(me, i);
    if (s.general(slot).owner != me) continue;
    if (s.general(slot).name.empty()) p.name(slot, "Генерал " + std::to_string(slot));
    if (number++ == 0 && target != 0 && s.year % 3 != 0) {
      orderGeneral(p, slot, Duty::Attack, target);
      setArmy(p, target, soldiersAtHome(s, me) / 2);
    } else {
      orderGeneral(p, slot, Duty::Defend, me);
    }
  }
  p.give({OrderType::DismissSoldiers, {std::min(1, c.unassignedSoldiers)}});
}

std::string temporaryFolder(const std::string& name) {
  const auto path = std::filesystem::path(testing::TempDir()) / ("general-" + name + "-" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(path);
  return path.string();
}

// Passes bytes on in pieces of random size, with pauses, until it is told to cut.
class Proxy {
public:
  explicit Proxy(std::uint16_t target) : target_(target), acceptor_(io_, {asio::ip::make_address("127.0.0.1"), 0}) {
    port = acceptor_.local_endpoint().port();
    accept();
    thread_ = std::thread([this] { io_.run(); });
  }
  ~Proxy() {
    asio::post(io_, [this] { acceptor_.close(); cutNow(); });
    io_.stop();
    thread_.join();
  }
  void cut() {
    std::promise<void> done;
    asio::post(io_, [&] { cutNow(); done.set_value(); });
    done.get_future().wait();
  }
  std::uint16_t port;
  std::atomic<bool> silent = false;  // swallows everything

private:
  using Socket = std::shared_ptr<asio::ip::tcp::socket>;
  void cutNow() {
    std::error_code e;
    for (auto& s : sockets_) s->close(e);
    sockets_.clear();
  }
  void accept() {
    acceptor_.async_accept([this](std::error_code e, asio::ip::tcp::socket socket) {
      if (e) return;
      auto client = std::make_shared<asio::ip::tcp::socket>(std::move(socket)), service = std::make_shared<asio::ip::tcp::socket>(io_);
      service->connect({asio::ip::make_address("127.0.0.1"), target_}, e);
      sockets_.push_back(client);
      sockets_.push_back(service);
      pass(client, service);
      pass(service, client);
      accept();
    });
  }
  void pass(Socket from, Socket to) {
    auto buffer = std::make_shared<std::vector<char>>(1 + random_() % 700);
    from->async_read_some(asio::buffer(*buffer), [this, from, to, buffer](std::error_code e, std::size_t n) {
      if (e) {
        to->close(e);
        return;
      }
      auto pause = std::make_shared<asio::steady_timer>(io_, std::chrono::microseconds(random_() % 300));
      pause->async_wait([this, from, to, buffer, n, pause](std::error_code) {
        std::error_code problem;
        if (!silent) asio::write(*to, asio::buffer(buffer->data(), n), problem);
        if (!problem) pass(from, to);
      });
    });
  }
  asio::io_context io_;
  std::uint16_t target_;
  asio::ip::tcp::acceptor acceptor_;
  std::vector<Socket> sockets_;
  std::mt19937 random_{7};
  std::thread thread_;
};

// A connection without the manners of the real client.
class RawClient {
public:
  explicit RawClient(std::uint16_t port, bool greet = true) : context_(net::clientContext()), stream(io_, context_) {
    stream.next_layer().connect({asio::ip::make_address("127.0.0.1"), port});
    stream.handshake(asio::ssl::stream_base::client);
    if (greet) write(encode(net::Hello{}));
  }
  void write(const std::string& data) {
    std::error_code e;
    asio::write(stream, asio::buffer(data), e);
  }
  // Reads until the server closes. The last reason given, or nothing.
  std::optional<Reason> end() {
    std::optional<Reason> reason;
    for (;;) {
      const auto frame = read();
      if (!frame) return reason;
      if (frame->first == net::Kind::Closing) reason = net::decode<net::Closing>(frame->second).reason;
    }
  }
  std::optional<std::pair<net::Kind, std::string>> read() {
    std::error_code e;
    unsigned char header[5];
    asio::read(stream, asio::buffer(header), e);
    if (e) return {};
    std::string body((header[0] | header[1] << 8 | header[2] << 16) - 1u, '\0');
    asio::read(stream, asio::buffer(body), e);
    if (e) return {};
    return std::pair(static_cast<net::Kind>(header[4]), body);
  }

private:
  asio::io_context io_;
  asio::ssl::context context_;

public:
  asio::ssl::stream<asio::ip::tcp::socket> stream;
};

}  // namespace

TEST(Placement, FollowsTheOptions) {
  net::RoomOptions o;
  o.countries = 16;
  o.notInCorner = true;
  o.notNeighbours = true;
  o.threeNeighbours = true;
  std::vector<int> countries;
  int fewer = 0;
  for (std::uint32_t seed = 1; seed <= 6; ++seed) {
    const auto world = server::prepareGame(o, 3, seed, countries);
    const auto& s = world.state;
    ASSERT_EQ(countries.size(), 3u);
    for (int a : countries) {
      EXPECT_EQ(s.country(a).controller, Controller::Human);
      EXPECT_NE(s.map.at(0, 0), a);
      EXPECT_NE(s.map.at(99, 99), a);
      for (int b : countries) EXPECT_FALSE(a != b && s.relation(a, b).neighbour);
    }
    for (int c = 1; c <= s.countryCount; ++c) fewer += s.country(c).neighbours() < 3;
  }
  EXPECT_LT(fewer, 6);
  o.width = 60;  // is faster
  o.threeNeighbours = false;
  o.randomCount = true;
  std::set<int> counts;
  for (std::uint32_t seed = 1; seed <= 20; ++seed) counts.insert(server::prepareGame(o, 2, seed, countries).state.countryCount);
  EXPECT_GE(*counts.begin(), 10);
  EXPECT_GT(counts.size(), 5u);
  // Conditions that cannot be met must not take for ever.
  o = {};
  o.countries = o.players = 20;
  server::prepareGame(o, 20, 1, countries);
  EXPECT_EQ(countries.size(), 20u);
}

// Whose country a client knows, in the list of players and in the game itself.
static void checkWhatIsKnown(const NetworkClient& c, const GameState& truth, bool everything) {
  const auto& s = c.session->state;
  for (const auto& p : c.room.players) {
    int country = 0;
    for (int k = 1; k <= truth.countryCount; ++k)
      if (truth.country(k).ruler == p.name) country = k;
    ASSERT_NE(country, 0);
    const bool known = everything || p.id == c.me || !truth.country(country).alive;
    EXPECT_EQ(p.country, known ? country : 0) << p.name;
    EXPECT_EQ(s.country(country).ruler, known ? p.name : "");
    EXPECT_EQ(s.country(country).controller, known ? Controller::Human : Controller::Computer);
  }
}

// Adds the number of battles that can be read on the last page of the game.
static void playBesideALocalGame(std::size_t& described) {
  TestServer server;
  Clients clients;
  startGame(clients, server, 3, roomOptions());
  Session local(server.world().state);
  const ScriptLibrary library;
  for (int years = 0; years < 120 && !local.isOver(); ++years) {
    const int year = local.state.year;
    for (auto& c : clients.all) {
      if (!c->session->state.country(c->session->current).alive) continue;
      ASSERT_EQ(c->session->state.year, year);
      playSimply(c->session->player());
      c->endTurn(true);
    }
    do playSimply(local.player());
    while (local.endTurn(library) == Session::Step::NextPlayer);
    ASSERT_TRUE(clients.until([&] {
      return std::all_of(clients.all.begin(), clients.all.end(), [&](const auto& c) { return c->stage() == Stage::Over || c->session->state.year > year; });
    })) << "year " << year;
    auto world = server.world();
    if (!local.isOver()) {
      // At one computer, soldiers leave their posts at home when their player's turn begins,
      // on the server for everybody when the year does.
      auto same = local.state;
      for (auto& c : clients.all)
        if (same.country(c->session->current).alive) gatherSoldiers({same, c->session->current});
      ASSERT_TRUE(saveGame(world.state) == saveGame(same)) << "year " << year;
    }
    ASSERT_EQ(world.events.size(), local.events.size());
    for (auto& c : clients.all) checkWhatIsKnown(*c, world.state, local.isOver());
    // Everybody can read the battles of the last year, also on the last page of the game.
    for (auto& c : clients.all) {
      const auto expected = ownBattles(local, c->session->current), known = lastBattles(*c->session);
      ASSERT_EQ(known.size(), expected.size());
      for (std::size_t i = 0; i < known.size(); ++i) ASSERT_EQ(battleReport(*c->session, known[i]).size(), battleReport(local, expected[i]).size());
      described += local.isOver() ? known.size() : 0;
    }
  }
  for (auto& c : clients.all) EXPECT_EQ(c->corrections, 0);
  ASSERT_TRUE(local.isOver());
  ASSERT_TRUE(clients.until([&] { return clients.all[0]->stage() == Stage::Over; }));
  EXPECT_EQ(clients.all[0]->session->state.history, local.state.history);
}

// The heart of it: a network game goes exactly like a local one with the same orders.
TEST(Network, PlaysLikeALocalGame) {
  // Every game is another one, and a few end with a year without battles.
  std::size_t described = 0;
  for (int games = 0; games < 10 && described == 0 && !HasFailure(); ++games) playBesideALocalGame(described);
  EXPECT_GT(described, 0u);
}

TEST(Network, CountriesAreSecretUnlessTheHostShowsThem) {
  for (bool show : {false, true}) {
    TestServer server;
    Clients clients;
    auto options = roomOptions();
    options.showCountries = show;
    startGame(clients, server, 3, options);
    for (auto& c : clients.all) checkWhatIsKnown(*c, server.world().state, show);
    clients.all[0]->say("Hello");
    ASSERT_TRUE(clients.until([&] { return !clients.all[2]->chat.empty(); }));
    for (auto& c : clients.all) checkWhatIsKnown(*c, server.world().state, show);
    clients.all[0]->endGame();
    ASSERT_TRUE(clients.until([&] { return std::all_of(clients.all.begin(), clients.all.end(), [](const auto& c) { return c->stage() == Stage::Over; }); }));
    for (auto& c : clients.all) checkWhatIsKnown(*c, server.world().state, true);
  }
}

TEST(Network, WorksOverIPv4AndIPv6) {
  TestServer server;
  Clients clients;
  auto& four = clients.connect(server.port, "127.0.0.1");
  auto& six = clients.connect(server.port, "::1");
  auto& name = clients.connect(server.port, "localhost");
  four.createRoom("Четыре", roomOptions(), "geheim");
  ASSERT_TRUE(clients.until([&] { return four.stage() == Stage::Waiting; }));
  const auto room = four.ticket()->room;
  six.listRooms();
  ASSERT_TRUE(clients.until([&] { return six.rooms.size() == 1; }));
  EXPECT_TRUE(six.rooms[0].password);
  std::vector<Reason> refused;
  six.onChange = [&](Change c) { if (c == Change::Refused) refused.push_back(six.refusal.reason); };
  six.join(room, "Шесть", "wrong");
  ASSERT_TRUE(clients.until([&] { return refused.size() == 1; }));
  six.join(room, "Четыре", "geheim");
  ASSERT_TRUE(clients.until([&] { return refused.size() == 2; }));
  six.join(room, "Шесть", "geheim");
  ASSERT_TRUE(clients.until([&] { return six.stage() == Stage::Waiting; }));
  EXPECT_EQ(refused, (std::vector{Reason::WrongPassword, Reason::NameTaken}));
  name.join(room, "  Name ", "geheim");
  ASSERT_TRUE(clients.until([&] { return four.room.players.size() == 3; }));
  EXPECT_EQ(four.room.players[2].name, "Name");
  six.say("Привет!");
  ASSERT_TRUE(clients.until([&] { return four.chat.size() == 1 && name.chat.size() == 1; }));
  EXPECT_EQ(four.chat[0].sender, "Шесть");
  // The host leaves; the next one takes over.
  four.leaveRoom();
  ASSERT_TRUE(clients.until([&] { return six.isHost(); }));
}

TEST(Network, KnowsItsServer) {
  TestServer server;
  const auto print = server.ask([](auto& s) { return s.fingerprint(); });
  Clients clients;
  auto& c = clients.add();
  std::vector<Change> changes;
  c.onChange = [&](Change x) { changes.push_back(x); };
  c.connect({"127.0.0.1", server.port, ""}, "");
  ASSERT_TRUE(clients.until([&] { return c.stage() == Stage::Lobby; }));
  EXPECT_EQ(changes.front(), Change::UnknownServer);
  EXPECT_EQ(c.serverFingerprint, print);
  changes.clear();
  c.connect({"127.0.0.1", server.port, ""}, print);
  ASSERT_TRUE(clients.until([&] { return c.stage() == Stage::Lobby; }));
  EXPECT_EQ(changes.front(), Change::Connected);
  changes.clear();
  c.connect({"127.0.0.1", server.port, std::string(43, 'A')}, print);
  ASSERT_TRUE(clients.until([&] { return !changes.empty(); }));
  EXPECT_EQ(changes.front(), Change::WrongServer);
  EXPECT_EQ(c.stage(), Stage::Offline);
}

TEST(Network, TurnsEndByTheClock) {
  auto config = quickConfig();
  config.minute = 2s;
  TestServer server(config);
  Clients clients;
  auto options = roomOptions(2);
  options.minutes = 1;
  startGame(clients, server, 2, options);
  auto& a = *clients.all[0];
  auto& b = *clients.all[1];
  playSimply(a.session->player());
  const int sown = a.session->state.country(a.session->current).sown;
  ASSERT_GT(sown, 0);
  b.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return b.hasFinished(); }));
  EXPECT_EQ(a.session->state.year, 1);
  // It can be taken back while others are busy.
  b.endTurn(false);
  ASSERT_TRUE(clients.until([&] { return !b.hasFinished(); }));
  b.endTurn(true);
  // The orders given so far count, and the computer does not add any.
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 2; }));
  const auto world = server.world();
  EXPECT_EQ(world.state.history.at(0).at(static_cast<std::size_t>(a.session->current - 1)).harvest, 2 * sown);
  EXPECT_EQ(world.state.history.at(0).at(static_cast<std::size_t>(b.session->current - 1)).harvest, 0);
}

TEST(Network, PassLetsTheComputerPlay) {
  TestServer server;
  Clients clients;
  startGame(clients, server, 2, roomOptions(2));
  auto& a = *clients.all[0];
  a.pass();
  ASSERT_TRUE(clients.until([&] { return a.hasFinished() && a.corrections == 1; }));
  EXPECT_GT(a.session->state.country(a.session->current).sown, 0);
  EXPECT_EQ(a.session->state.year, 1);
}

TEST(Network, ThePlayerComesBack) {
  TestServer server;  // waits long enough even on a busy computer
  Proxy proxy(server.port);
  Clients clients;
  startGame(clients, server, 2, roomOptions(2), {server.port, proxy.port});
  auto& a = *clients.all[0];
  auto& b = *clients.all[1];
  // A short interruption: nobody loses anything, not even orders given meanwhile.
  proxy.cut();
  ASSERT_TRUE(clients.until([&] { return b.isLost(); }));
  playSimply(b.session->player());
  const auto expected = net::ownChecksum(b.session->state, b.session->current);
  a.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return !b.isLost() && b.corrections == 1; }));
  EXPECT_EQ(net::ownChecksum(b.session->state, b.session->current), expected);
  b.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 2 && b.session->state.year == 2; }));

}

TEST(Network, TheComputerPlaysForThoseWhoStayAway) {
  using Clock = std::chrono::steady_clock;
  auto config = quickConfig();
  config.grace = 3s;
  TestServer server(config);
  Clients clients;
  startGame(clients, server, 2, roomOptions(2));
  auto& a = *clients.all[0];
  auto& b = *clients.all[1];
  for (auto& c : clients.all) c->endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 2 && b.session->state.year == 2; }));
  // The others wait a while, and from the next year on no longer.
  const auto ticket = *b.ticket();
  auto time = Clock::now();
  b.disconnect();
  a.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 3; }));
  EXPECT_GE(Clock::now() - time, config.grace - 100ms);
  time = Clock::now();
  a.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 4; }));
  EXPECT_LT(Clock::now() - time, config.grace - 100ms);
  const auto world = server.world();
  int lost = 1;
  while (world.state.country(lost).ruler != "P1") ++lost;
  EXPECT_GT(world.state.history.at(1).at(static_cast<std::size_t>(lost - 1)).harvest, 0);

  // Back again, from another program.
  auto& c = clients.add();
  c.resume(ticket, "");
  ASSERT_TRUE(clients.until([&] { return c.session != nullptr; }));
  EXPECT_EQ(c.session->state.year, 4);
  EXPECT_EQ(c.session->current, lost);
  a.endTurn(true);
  c.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return c.session->state.year == 5; }));
  // The same token elsewhere replaces the connection.
  Reason reason{};
  c.onChange = [&](Change x) { if (x == Change::Left) reason = c.reason; };
  auto& d = clients.add();
  d.resume(ticket, "");
  ASSERT_TRUE(clients.until([&] { return d.session && c.stage() == Stage::Offline; }));
  EXPECT_EQ(reason, Reason::Replaced);
  EXPECT_TRUE(clients.until([&] { return a.player(d.me)->connected; }));
}

TEST(Network, SurvivesABadConnection) {
  TestServer server;
  Proxy proxy(server.port);
  Clients clients;
  startGame(clients, server, 2, roomOptions(2), {proxy.port, proxy.port});
  std::mt19937 random(3);
  for (int year = 1; year <= 12; ++year) {
    for (auto& c : clients.all) {
      if (!c->session->state.country(c->session->current).alive) return;
      playSimply(c->session->player());
      if (random() % 3 == 0) proxy.cut();
      clients.run(std::chrono::milliseconds(random() % 30));
      ASSERT_TRUE(clients.until([&] { return !c->isLost(); }));
    }
    // The message about the end of the turn may be lost too, so it is repeated like a player would.
    ASSERT_TRUE(clients.until([&] {
      bool all = true;
      for (auto& c : clients.all) {
        if (c->stage() == Stage::Over || c->session->state.year > year) continue;
        all = false;
        if (!c->isLost() && !c->hasFinished()) c->endTurn(true);
      }
      return all;
    }, 20s)) << "year " << year;
    if (clients.all[0]->stage() == Stage::Over) return;
    const auto world = server.world();
    for (auto& c : clients.all)
      ASSERT_EQ(net::ownChecksum(world.state, c->session->current), net::ownChecksum(c->session->state, c->session->current));
  }
}

TEST(Network, ContinuesAfterARestart) {
  auto config = quickConfig();
  config.dataFolder = temporaryFolder("restart");
  auto server = std::make_unique<TestServer>(config);
  config.port = server->port;
  const auto print = server->ask([](auto& s) { return s.fingerprint(); });
  Clients clients;
  startGame(clients, *server, 2, roomOptions(2));
  for (auto& c : clients.all) c->endTurn(true);
  ASSERT_TRUE(clients.until([&] { return clients.all[0]->session->state.year == 2 && clients.all[1]->session->state.year == 2; }));
  auto& a = *clients.all[0];
  playSimply(a.session->player());
  a.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.hasFinished(); }));
  const auto before = server->world();
  server.reset();  // stopped in the middle of a year: this year's orders are kept
  ASSERT_TRUE(clients.until([&] { return a.isLost() && clients.all[1]->isLost(); }));
  server = std::make_unique<TestServer>(config);
  EXPECT_EQ(server->ask([](auto& s) { return s.fingerprint(); }), print);
  ASSERT_EQ(server->ask([](auto& s) { return s.rooms().size(); }), 1u);
  EXPECT_EQ(saveGame(server->world().state), saveGame(before.state));
  ASSERT_TRUE(clients.until([&] { return !a.isLost() && !clients.all[1]->isLost(); }));
  for (auto& c : clients.all) c->endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 3 && clients.all[1]->session->state.year == 3; }));

  // Killed: the current year starts again, but the last one is not lost.
  const auto start = server->world();
  playSimply(a.session->player());
  clients.run(150ms);
  server->crash();
  server = std::make_unique<TestServer>(config);
  EXPECT_EQ(saveGame(server->world().state), saveGame(start.state));
  ASSERT_TRUE(clients.until([&] { return clients.all[1]->isLost() && a.isLost(); }));
  ASSERT_TRUE(clients.until([&] { return !a.isLost() && !clients.all[1]->isLost(); }));
  for (auto& c : clients.all) c->endTurn(true);
  ASSERT_TRUE(clients.until([&] { return a.session->state.year == 4 && clients.all[1]->session->state.year == 4; }));

  // A damaged file is left alone and does not keep the server from starting.
  server.reset();
  for (const auto& entry : std::filesystem::directory_iterator(config.dataFolder)) {
    if (!entry.path().filename().string().starts_with("room-")) {
#ifndef _WIN32
      if (entry.path().filename() == "key.pem") {
        EXPECT_EQ(entry.status().permissions(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
      }
#endif
      continue;
    }
    std::fstream file(entry.path(), std::ios::in | std::ios::out | std::ios::binary);
    file.seekp(5000);
    file.put('x').put('y').put('z');
  }
  server = std::make_unique<TestServer>(config);
  EXPECT_EQ(server->ask([](auto& s) { return s.rooms().size(); }), 0u);
  server.reset();
  std::filesystem::remove_all(config.dataFolder);
}

// "shared/classic" only holds what the original players share: countries using it would stand idle.
TEST(Network, OnlyRealComputerPlayers) {
  TestServer server;
  Clients clients;
  auto& host = clients.connect(server.port);
  EXPECT_EQ(host.welcome.scripts, (std::vector<std::string>{"advanced", "standard", "strategist"}));
  Reason refused{};
  host.onChange = [&](Change c) { if (c == Change::Refused) refused = host.refusal.reason; };
  auto options = roomOptions();
  options.script = "shared/classic";
  host.createRoom("Host", options, "");
  ASSERT_TRUE(clients.until([&] { return refused == Reason::BadOptions; }));
  host.createRoom("Host", roomOptions(), "");
  ASSERT_TRUE(clients.until([&] { return host.stage() == Stage::Waiting; }));
  refused = {};
  host.setOptions(options);
  ASSERT_TRUE(clients.until([&] { return refused == Reason::BadOptions; }));
}

TEST(Network, GivesTheHostControl) {
  TestServer server;
  Clients clients;
  startGame(clients, server, 3, roomOptions());
  auto& host = *clients.all[0];
  auto& guest = *clients.all[1];
  Reason refused{};
  guest.onChange = [&](Change c) { if (c == Change::Refused) refused = guest.refusal.reason; };
  guest.removePlayer(host.me);
  ASSERT_TRUE(clients.until([&] { return refused == Reason::NotAllowed; }));
  refused = {};
  guest.endGame();
  ASSERT_TRUE(clients.until([&] { return refused == Reason::NotAllowed; }));
  host.setTurnLength(9);
  ASSERT_TRUE(clients.until([&] { return guest.turn.limited && guest.secondsLeft() > 500; }));

  auto& third = *clients.all[2];
  Reason reason{};
  third.onChange = [&](Change c) { if (c == Change::Left) reason = third.reason; };
  const int country = third.session->current;
  const auto ticket = *third.ticket();
  host.removePlayer(third.me);
  ASSERT_TRUE(clients.until([&] { return third.stage() == Stage::Offline; }));
  EXPECT_EQ(reason, Reason::Removed);
  EXPECT_EQ(server.world().state.country(country).controller, Controller::Computer);
  auto& again = clients.add();
  bool failed = false;
  again.onChange = [&](Change c) { failed |= c == Change::Refused; };
  again.resume(ticket, "");
  ASSERT_TRUE(clients.until([&] { return failed; }));
  EXPECT_EQ(again.refusal.reason, Reason::UnknownToken);

  // The game goes on without the third.
  host.endTurn(true);
  guest.endTurn(true);
  ASSERT_TRUE(clients.until([&] { return host.session->state.year == 2 && guest.session->state.year == 2; }));
  host.endGame();
  ASSERT_TRUE(clients.until([&] { return guest.stage() == Stage::Over && host.stage() == Stage::Over; }));
  EXPECT_TRUE(guest.stopped);
  EXPECT_EQ(guest.session->state.history.size(), 1u);
  EXPECT_EQ(guest.session->state.map.owner, server.world().state.map.owner);  // nothing is hidden any more
  EXPECT_GT(guest.session->state.history[0][static_cast<std::size_t>(host.session->current - 1)].area, 0);
  // Its result stays on the screen when the server goes away.
  server.stop();
  clients.run(50ms);
  EXPECT_EQ(guest.stage(), Stage::Over);
  EXPECT_TRUE(guest.session);
}

TEST(Network, FindsANewHostAndPauses) {
  auto config = quickConfig();
  config.grace = 100ms;
  config.hostAbsence = 200ms;
  config.minute = 300ms;
  TestServer server(config);
  Clients clients;
  auto options = roomOptions(2);
  options.minutes = 1;
  startGame(clients, server, 2, options);
  auto& a = *clients.all[0];
  auto& b = *clients.all[1];
  const auto one = *a.ticket();
  a.disconnect();
  ASSERT_TRUE(clients.until([&] { return b.isHost(); }));
  const auto two = *b.ticket();
  b.disconnect();
  clients.run(300ms);
  const int year = server.world().state.year;
  clients.run(700ms);
  EXPECT_EQ(server.world().state.year, year);
  a.resume(one, "");
  ASSERT_TRUE(clients.until([&] { return a.session != nullptr; }));
  ASSERT_TRUE(clients.until([&] { return a.session->state.year > year; }));
}

TEST(Network, AllComeBackToTheirOwnCountries) {
  auto config = quickConfig();
  config.grace = 1500ms;
  TestServer server(config);
  Clients clients;
  auto options = roomOptions(5);
  options.countries = 10;
  startGame(clients, server, 5, options);
  std::vector<Ticket> tickets;
  std::vector<int> countries;
  for (auto& c : clients.all) {
    c->endTurn(true);
    tickets.push_back(*c->ticket());
    countries.push_back(c->session->current);
  }
  ASSERT_TRUE(clients.until([&] { return std::all_of(clients.all.begin(), clients.all.end(), [](const auto& c) { return c->session->state.year == 2; }); }));
  // One leaves on purpose, the others lose their connection, for longer than anybody would wait.
  clients.all[0]->leaveRoom();
  clients.run(50ms);
  for (auto& c : clients.all) c->disconnect();
  clients.run(config.grace + 500ms);
  EXPECT_EQ(server.world().state.year, 2);
  // Back in another order and from other programs. The first one is quick and still has to wait.
  Clients back;
  back.all.resize(5);
  for (auto& c : back.all) c = std::make_unique<NetworkClient>();
  for (std::size_t i : {3u, 0u, 4u, 2u, 1u}) {
    auto& c = *back.all[i];
    c.resume(tickets[i], "");
    ASSERT_TRUE(back.until([&] { return c.session != nullptr; }));
    EXPECT_EQ(c.session->current, countries[i]);
    EXPECT_EQ(c.session->state.country(countries[i]).ruler, "P" + std::to_string(i));
    EXPECT_EQ(c.session->state.year, 2);
    c.endTurn(true);
    back.run(20ms);
  }
  ASSERT_TRUE(back.until([&] { return std::all_of(back.all.begin(), back.all.end(), [](const auto& c) { return c->session->state.year == 3; }); }));
}

TEST(Network, AbandonedGamesAreDeleted) {
  auto config = quickConfig();
  config.dataFolder = temporaryFolder("abandoned");
  config.abandoned = 600ms;
  const auto saved = [&] {
    int n = 0;
    for (const auto& entry : std::filesystem::directory_iterator(config.dataFolder)) n += entry.path().filename().string().starts_with("room-");
    return n;
  };
  auto server = std::make_unique<TestServer>(config);
  const auto rooms = [&] { return server->ask([](auto& s) { return s.rooms().size(); }); };
  Clients clients;
  startGame(clients, *server, 2, roomOptions(2));
  // Not while anybody is there.
  clients.all[1]->disconnect();
  clients.run(900ms);
  EXPECT_EQ(rooms(), 1u);
  clients.all[0]->disconnect();
  clients.run(100ms);
  EXPECT_EQ(saved(), 1);
  // The time during which the server is off does not count.
  server.reset();
  clients.run(700ms);
  server = std::make_unique<TestServer>(config);
  EXPECT_EQ(rooms(), 1u);
  EXPECT_TRUE(clients.until([&] { return rooms() == 0; }));
  EXPECT_EQ(saved(), 0);
  server.reset();
  std::filesystem::remove_all(config.dataFolder);
}

TEST(Limits, StopStrangers) {
  auto config = quickConfig();
  config.connection.handshake = 1s;
  config.connection.silence = 2s;
  config.connection.ping = 500ms;
  config.connectionsPerAddress = 6;
  config.roomsPerAddress = 1;
  TestServer server(config);
  const auto hello = [] { return encode(net::Hello{}); };

  EXPECT_EQ(RawClient(server.port, false).end(), std::nullopt);  // says nothing
  {
    RawClient c(server.port, false);
    c.write(encode(net::ListRooms{}));
    EXPECT_EQ(c.end(), Reason::Protocol);
  }
  {
    RawClient c(server.port, false);
    c.write(encode(net::Hello{99, "future"}));
    EXPECT_EQ(c.end(), Reason::WrongVersion);
  }
  {
    RawClient c(server.port);
    c.write(net::encode(static_cast<net::Kind>(200), ""));
    EXPECT_EQ(c.end(), Reason::Protocol);
  }
  {
    RawClient c(server.port);
    c.write(encode(net::ListRooms{}) + net::encode(net::Kind::Chat, "\xff\xff"));
    EXPECT_EQ(c.end(), Reason::Protocol);
  }
  {
    RawClient c(server.port);
    c.write(std::string("\xff\xff\xff\x7f", 4));  // a message of 2 GB
    EXPECT_EQ(c.end(), std::nullopt);
  }
  {
    RawClient c(server.port);
    c.write(std::string(4, '\0'));
    EXPECT_EQ(c.end(), std::nullopt);
  }
  {
    RawClient c(server.port);
    std::string flood;
    for (int i = 0; i < 400; ++i) flood += encode(net::ListRooms{});
    c.write(flood);
    EXPECT_EQ(c.end(), Reason::TooFast);
  }
  {
    // Half a message, then silence. Pings are not answered either.
    RawClient c(server.port);
    c.write(encode(net::ListRooms{}).substr(0, 3));
    EXPECT_EQ(c.end(), std::nullopt);
  }
  {
    // No encryption at all.
    asio::io_context io;
    asio::ip::tcp::socket s(io);
    s.connect({asio::ip::make_address("127.0.0.1"), server.port});
    asio::write(s, asio::buffer(std::string("GET / HTTP/1.1\r\n\r\n")));
    std::error_code e;
    char data[1000];
    while (!e) s.read_some(asio::buffer(data), e);
  }
  // More connections than allowed.
  Clients clients;
  ASSERT_TRUE(clients.until([&] { return server.ask([](auto& s) { return s.visitorCount(); }) == 0; }));
  for (int i = 0; i < 6; ++i) clients.connect(server.port);
  auto& extra = clients.add();
  bool failed = false;
  extra.onChange = [&](Change c) { failed |= c == Change::Failed; };
  extra.connect({"127.0.0.1", server.port, ""}, "");
  ASSERT_TRUE(clients.until([&] { return failed; }));

  auto& a = *clients.all[0];
  auto& b = *clients.all[1];
  Reason refused{};
  b.onChange = [&](Change c) { if (c == Change::Refused) refused = b.refusal.reason; };
  a.createRoom("A", roomOptions(), "pw");
  ASSERT_TRUE(clients.until([&] { return a.stage() == Stage::Waiting; }));
  b.createRoom("B", roomOptions(), "");
  ASSERT_TRUE(clients.until([&] { return refused == Reason::TooManyRooms; }));
  for (int i = 0; i < 5; ++i) {
    refused = {};
    b.join(a.ticket()->room, "B", "guess");
    ASSERT_TRUE(clients.until([&] { return refused == Reason::WrongPassword; }));
  }
  b.join(a.ticket()->room, "B", "pw");
  ASSERT_TRUE(clients.until([&] { return refused == Reason::TooManyAttempts; }));

  Reason slow{};
  a.onChange = [&](Change c) { if (c == Change::Refused) slow = a.refusal.reason; };
  for (int i = 0; i < 6; ++i) a.say("spam");
  ASSERT_TRUE(clients.until([&] { return slow == Reason::TooFast; }));
  EXPECT_EQ(a.chat.size(), 5u);
  // The well-behaved clients answered every ping, so they are still here.
  clients.run(2500ms);
  EXPECT_EQ(b.stage(), Stage::Lobby);
  EXPECT_EQ(a.stage(), Stage::Waiting);
  (void)hello;
}

TEST(Limits, NoticeASilentServer) {
  TestServer server;
  Proxy proxy(server.port);
  Clients clients;
  auto& c = clients.add();
  c.limits.ping = 200ms;
  c.limits.silence = 1s;
  c.connect({"127.0.0.1", proxy.port, ""}, "");
  ASSERT_TRUE(clients.until([&] { return c.stage() == Stage::Lobby; }));
  clients.run(1500ms);
  ASSERT_EQ(c.stage(), Stage::Lobby);
  proxy.silent = true;
  ASSERT_TRUE(clients.until([&] { return c.stage() == Stage::Offline; }, 5s));
}

TEST(Limits, AddressesOfOnePersonCountAsOne) {
  const auto key = [](const char* a) { return server::addressKey(asio::ip::make_address(a)); };
  EXPECT_EQ(key("2001:db8:1:2:3:4:5:6"), key("2001:db8:1:2:ffff::1"));
  EXPECT_NE(key("2001:db8:1:2::1"), key("2001:db8:1:3::1"));
  EXPECT_NE(key("1.2.3.4"), key("1.2.3.5"));
  EXPECT_EQ(key("::ffff:1.2.3.4"), key("1.2.3.4"));
}

TEST(Tickets, AreRemembered) {
  const Ticket t{"[::1]:99", 0xfffffff0u, std::string("\x00\x01\xff\x80" "123456789abc", 16)};
  const auto back = Ticket::parse(t.text());
  ASSERT_TRUE(back);
  EXPECT_EQ(back->token, t.token);
  EXPECT_EQ(back->room, t.room);
  EXPECT_EQ(back->address, t.address);
  for (const char* bad : {"", "abc 1 x", "zz 1 localhost"}) EXPECT_FALSE(Ticket::parse(bad));
}
