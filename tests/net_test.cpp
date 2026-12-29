#include <gtest/gtest.h>

#include <random>

#include "ai/script_host.h"
#include "engine/game.h"
#include "engine/save.h"
#include "net/connection.h"
#include "net/messages.h"
#include "net/wire.h"

using namespace general;
using namespace general::net;

namespace {

std::string content(const std::string& frame) { return frame.substr(5); }

// A game between computer players, three of whom count as humans.
World newWorld(std::uint32_t seed, int width = 60, int countries = 9) {
  GameSetup setup;
  setup.width = width;
  setup.seed = seed;
  for (int i = 0; i < countries; ++i) setup.players.push_back({"#x" + std::to_string(i), Controller::Computer, "advanced", "R" + std::to_string(i)});
  World world;
  world.state = newGame(setup);
  return world;
}

void playYear(World& world, const ScriptLibrary& library) {
  beginComputerTurns(world.state);
  playComputerTurns(world.state, library);
  world.rememberYear();
  world.events = processYear(world.state);
}

}  // namespace

TEST(Wire, RefusesBadText) {
  for (const char* good : {"", "Leto", "Иван Грозный", "Zażółć", "日本 🙂"}) EXPECT_TRUE(isCleanText(good)) << good;
  for (const char* bad : {"a\nb", "\x01", "\x7f", "\xff", "\xc3", "\xc0\xaf", "\xed\xa0\x80", "\xe2\x80\xae" "abc", "\xf4\x90\x80\x80", "\xc2\x85"})
    EXPECT_FALSE(isCleanText(bad)) << bad;
  Out out;
  EXPECT_THROW(out.text("12345", 4), WireError);
  EXPECT_EQ(letters("Иван"), 4);
}

TEST(Wire, UsesAsManyBytesAsNeeded) {
  Out out;
  int a = 200, b = 60000, c = -5;
  number(out, a, 0, 255);
  number(out, b, 0, 65535);
  number(out, c, -10, 10);
  EXPECT_EQ(out.data, std::string("\xc8\x60\xea\xfb\xff\xff\xff", 7));
  In in(out.data);
  EXPECT_THROW(number(in, a, 0, 100), WireError);
}

TEST(Messages, SurviveTheJourney) {
  CreateRoom create{"Иван", "секрет", {}};
  create.options.name = "Room";
  create.options.minutes = 7;
  create.options.showCountries = true;
  const auto back = decode<CreateRoom>(content(encode(create)));
  EXPECT_EQ(back.nickname, create.nickname);
  EXPECT_EQ(back.password, create.password);
  EXPECT_EQ(back.options, create.options);

  Orders orders{3, 77, {{{OrderType::SetTroops, {4, 10, 20, 30}}}, {{}, 24, "Кутузов"}}};
  const auto o = decode<Orders>(content(encode(orders)));
  ASSERT_EQ(o.commands.size(), 2u);
  EXPECT_EQ(o.first, 77u);
  EXPECT_EQ(o.commands[0].order.args, orders.commands[0].order.args);
  EXPECT_EQ(o.commands[1].general, 24);
  EXPECT_EQ(o.commands[1].name, "Кутузов");
  EXPECT_THROW(decode<Orders>(content(encode(orders)) + "x"), WireError);
  EXPECT_THROW(decode<Ready>(std::string_view("\x02", 1)), WireError);
  // The largest possible batch still fits.
  Orders large{1, 1, std::vector<Command>(static_cast<std::size_t>(kMostCommands), Command{{OrderType::SetTroops, {1, 2, 3, 4}}})};
  EXPECT_LE(encode(large).size(), kLargestFromClient);
}

TEST(Messages, SurviveDamage) {
  const ScriptLibrary library;
  auto world = newWorld(5);
  for (int i = 0; i < 30; ++i) playYear(world, library);
  GameOver over{false, world.state};
  RoomState room;
  room.options.name = "x";
  room.players = {{1, 2, "a", true, true}, {2, 5, "b", false, true}};
  const std::vector<std::pair<std::string, std::function<void(std::string_view)>>> samples{
      {encode(CreateRoom{"a", "b", room.options}), [](auto s) { decode<CreateRoom>(s); }},
      {encode(Orders{1, 1, {{{OrderType::Sow, {5}}}, {{}, 3, "x"}}}), [](auto s) { decode<Orders>(s); }},
      {encode(room), [](auto s) { decode<RoomState>(s); }},
      {encode(RoomList{{RoomInfo{1, "x", Phase::Playing, true, 4, 2, 3, 100, 10, 5}}}), [](auto s) { decode<RoomList>(s); }},
      {encode(TurnState{4, true, false, false, 60, {1, 2}}), [](auto s) { decode<TurnState>(s); }},
      {encode(over), [](auto s) { decode<GameOver>(s); }},
      {encode(makeView(world, 1)), [](auto s) { decodeView(s); }},
  };
  std::mt19937 random(1);
  for (const auto& [frame, read] : samples) {
    const auto good = content(frame);
    ASSERT_NO_THROW(read(good));
    int refused = 0;
    const int rounds = good.size() > 5000 ? 400 : 3000;
    for (int i = 0; i < rounds; ++i) {
      auto bad = good;
      for (unsigned k = 0; k <= random() % 4; ++k) {
        if (bad.empty()) break;
        const auto at = random() % bad.size();
        switch (random() % 4) {
          case 0: bad[at] = static_cast<char>(random()); break;
          case 1: bad.resize(at); break;
          case 2: bad.insert(at, 1, static_cast<char>(random())); break;
          default: bad[at] = static_cast<char>(bad[at] ^ (1 << random() % 8)); break;
        }
      }
      try {
        read(bad);
      } catch (const WireError&) {
        ++refused;
      }
    }
    EXPECT_GT(refused, 0);
  }
}

TEST(Views, ReachThePlayerUnchanged) {
  const ScriptLibrary library;
  std::size_t largest = 0;
  for (std::uint32_t seed : {1u, 2u, 3u}) {
    auto world = newWorld(seed, seed == 3 ? 100 : 60, seed == 3 ? 20 : 9);
    while (world.state.outcome == Outcome::Running) {
      playYear(world, library);
      for (int me = 1; me <= world.state.countryCount; ++me) {
        if (!world.state.country(me).alive && world.state.year % 10 != 0) continue;
        const auto frame = encode(makeView(world, me));
        largest = std::max(largest, frame.size());
        const auto view = decodeView(content(frame));
        ASSERT_EQ(encode(view), frame);
        const auto& s = view.state;
        ASSERT_EQ(ownChecksum(s, me), ownChecksum(world.state, me));
        ASSERT_EQ(s.country(me).area, world.state.country(me).area);
        for (int c = 1; c <= s.countryCount; ++c) {
          if (!world.sees(me, c)) {
            ASSERT_EQ(s.country(c).area, 0);
            ASSERT_EQ(s.country(c).population(), 0);
          } else {
            ASSERT_EQ(s.country(c).population(), world.state.country(c).population());
            ASSERT_EQ(s.relation(c, me).attitude, c == me ? 100 : world.state.relation(c, me).attitude);
          }
        }
      }
    }
    ASSERT_LE(encode(GameOver{false, world.state}).size(), kLargestFromServer);
  }
  EXPECT_LE(largest, kLargestFromServer);
}

// Changes everything a player must not know. If a view changes too, it gives something away.
TEST(Views, KeepSecrets) {
  const ScriptLibrary library;
  int hiddenLand = 0, hiddenBattles = 0;
  for (std::uint32_t seed : {11u, 12u, 13u}) {
    auto world = newWorld(seed, 70, 12);
    for (int years = 0; years < 60 && world.state.outcome == Outcome::Running; ++years) {
      playYear(world, library);
      if (years % 4 != 0) continue;
      for (int me = 1; me <= world.state.countryCount; ++me) {
        auto other = world;
        auto& s = other.state;
        s.rng = Rng(12345);
        s.saves += 3;
        s.history.clear();
        std::vector<int> hidden;
        for (int c = 1; c <= s.countryCount; ++c) {
          auto& k = s.country(c);
          k.personality = k.personality % 3 + 1;
          k.script = "other";
          k.memory["x"] = 1;
          k.battleMorale += 7;
          for (int j = 1; j <= s.countryCount; ++j) s.relation(c, j).anger += 1;
          if (c == me) continue;
          if (k.alive) k.ruler = "somebody else", k.controller = Controller::Human;
          k.timesAttacked += 1;
          k.landGained += 1;
          k.money += 100;
          k.grain += 100;
          k.sown += 1;
          k.idleScientists += 1;
          for (auto& x : k.sciences) x.level += 1, x.value += 1, x.progress += 1, x.scientists += 1;
          if (other.sees(me, c)) {
            // The sum is public to neighbours, but not what it consists of.
            k.soldiers += k.peasants;
            k.peasants = 0;
          } else {
            k.peasants += 50;
            k.area += 1;
            if (k.alive) hidden.push_back(c);
          }
          for (int j = 1; j <= s.countryCount; ++j) {
            auto& r = s.relation(c, j);
            r.troops[0] += 5;
            r.general = 3;
            if (j != me || !other.sees(me, c)) r.attitude = 100 - r.attitude;
          }
        }
        for (int slot = 1; slot <= kMaxGenerals; ++slot) {
          auto& g = s.general(slot);
          g.deathAge += 5;
          if (g.owner == me) continue;
          g.owner = 0;
          g.age += 1;
          g.skill += 1;
        }
        if (hidden.size() >= 2)
          for (auto& owner : s.map.owner)
            if (owner == hidden[0]) owner = static_cast<std::uint8_t>(hidden[1]), ++hiddenLand;
        const auto sight = other.oldSight[static_cast<std::size_t>(me)];
        for (auto& owner : other.oldOwners)
          if ((sight >> owner & 1u) == 0) owner = 0;
        for (auto& e : other.events) {
          if (e.visibleTo(me)) continue;
          if (e.isPublicBattle()) ++hiddenBattles;
          e.general = e.enemyGeneral = 1;
          for (int& v : e.values) v += 1;
          if (!e.isPublicBattle()) e.country = e.other = me == 1 ? 2 : 1;
        }
        // Events nobody else may see belong to one country; moving them must not matter.
        std::erase_if(other.events, [&](const Event& e) { return !e.visibleTo(me) && !e.isPublicBattle(); });
        const auto a = encode(makeView(world, me)), b = encode(makeView(other, me));
        ASSERT_EQ(a, b) << "seed " << seed << ", year " << world.state.year << ", country " << me;
      }
    }
  }
  EXPECT_GT(hiddenLand, 1000);
  EXPECT_GT(hiddenBattles, 100);
}

TEST(Views, ShowWhoPlaysOnlyWhenTheyMay) {
  auto world = newWorld(1);
  auto& s = world.state;
  for (int c : {1, 2, 3}) s.country(c).controller = Controller::Human;
  s.country(3).alive = false;
  const auto secret = decodeView(content(encode(makeView(world, 1)))).state, open = decodeView(content(encode(makeView(world, 1, true)))).state;
  for (int c = 1; c <= s.countryCount; ++c) {
    const bool known = c == 1 || c == 3;
    EXPECT_EQ(secret.country(c).ruler, known ? s.country(c).ruler : "") << c;
    EXPECT_EQ(secret.country(c).controller, known ? Controller::Human : Controller::Computer) << c;
    EXPECT_EQ(open.country(c).ruler, s.country(c).ruler) << c;
    EXPECT_EQ(open.country(c).controller, s.country(c).controller) << c;
  }
}

TEST(Addresses, AreUnderstood) {
  Address a;
  const std::string print(43, 'A');
  ASSERT_TRUE(Address::parse(" game.example.org ", a));
  EXPECT_EQ(a.host, "game.example.org");
  EXPECT_EQ(a.port, kDefaultPort);
  ASSERT_TRUE(Address::parse("1.2.3.4:99#" + print, a));
  EXPECT_EQ(a.port, 99);
  EXPECT_EQ(a.fingerprint, print);
  EXPECT_EQ(a.text(), "1.2.3.4:99");
  ASSERT_TRUE(Address::parse("[2001:db8::1]:99", a));
  EXPECT_EQ(a.host, "2001:db8::1");
  EXPECT_EQ(a.text(), "[2001:db8::1]:99");
  ASSERT_TRUE(Address::parse("2001:db8::1", a));
  EXPECT_EQ(a.port, kDefaultPort);
  EXPECT_EQ(a.text(), "[2001:db8::1]");
  for (const char* bad : {"", ":5", "a:", "a:0", "a:70000", "a:5x", "[::1", "[::1]x", "a b", "a#short", "http://a"}) EXPECT_FALSE(Address::parse(bad, a)) << bad;
}

TEST(Addresses, LeadToAKnownServer) {
  const std::string print(43, 'A'), other(43, 'B');
  Address server, a;
  ASSERT_TRUE(Address::parse("game.example.org:24545#" + print, server));
  for (const auto& same : {std::string("game.example.org"), std::string("Game.Example.ORG."), "game.example.org:24545#" + print}) {
    ASSERT_TRUE(Address::parse(same, a));
    EXPECT_TRUE(a.leadsTo(server)) << same;
  }
  // Another key is somebody's wish, not a mistake.
  for (const auto& different : {std::string("game.example.org:24546"), std::string("example.org"), "game.example.org#" + other}) {
    ASSERT_TRUE(Address::parse(different, a));
    EXPECT_FALSE(a.leadsTo(server)) << different;
  }
}

TEST(Crypto, ProtectsPasswords) {
  const auto hash = hashPassword("secret");
  EXPECT_NE(hash, hashPassword("secret"));
  EXPECT_TRUE(checkPassword("secret", hash));
  EXPECT_FALSE(checkPassword("Secret", hash));
  EXPECT_FALSE(checkPassword("secret", ""));
  EXPECT_TRUE(isFingerprint(fingerprintOf(makeIdentity())));
}
