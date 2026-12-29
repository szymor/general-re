// The parts of the client that work without a window.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <regex>
#include <set>

#include "client/core/files.h"
#include "client/core/orders.h"
#include "client/core/outlook.h"
#include "client/core/records.h"
#include "client/core/report.h"
#include "client/core/session.h"
#include "client/core/texts.h"
#include "net/messages.h"
#include "engine/economy.h"
#include "engine/orders.h"
#include "engine/save.h"

using namespace general;

namespace {

GameState makeGame(int countries, int humans, std::uint32_t seed = 5, Difficulty difficulty = Difficulty::Normal) {
  GameSetup g;
  g.width = difficulty == Difficulty::Expert ? 100 : 60;
  g.difficulty = difficulty;
  g.seed = seed;
  for (int i = 0; i < countries; ++i) g.players.push_back({"#russia", i < humans ? Controller::Human : Controller::Computer, "advanced", i < humans ? "Player" : ""});
  return newGame(g);
}

std::set<std::string> placeholders(const std::string& text) {
  std::set<std::string> found;
  static const std::regex pattern(R"(\{\d\})");
  for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) found.insert(it->str());
  return found;
}

int firstNeighbour(const GameState& s, int country) {
  for (int c = 1; c <= s.countryCount; ++c)
    if (s.relation(country, c).neighbour) return c;
  return 0;
}

class TemporaryFile {
public:
  explicit TemporaryFile(const std::string& name) : path(std::filesystem::temp_directory_path() / ("general-test-" + std::to_string(std::random_device{}()) + name)) {}
  ~TemporaryFile() { std::error_code e; std::filesystem::remove(path, e); }
  std::filesystem::path path;
};

}  // namespace

TEST(Texts, LanguagesHaveTheSameTextsAndPlaceholders) {
  const auto english = Texts::all("en");
  ASSERT_GT(english.size(), 400u);
  for (const auto& language : Texts::languages()) {
    const auto other = Texts::all(language);
    for (const auto& [key, text] : english) {
      ASSERT_TRUE(other.count(key)) << language << " lacks " << key;
      EXPECT_FALSE(other.at(key).empty()) << key;
      // "#" may be repeated, but each value has to appear.
      EXPECT_EQ(placeholders(text), placeholders(other.at(key))) << language << ": " << key;
    }
    for (const auto& [key, text] : other) EXPECT_TRUE(english.count(key)) << language << " has an unknown " << key;
  }
}

TEST(Texts, EveryTextUsedByTheProgramExists) {
  const auto english = Texts::all("en");
  for (int i = 0; i < net::kReasons; ++i) EXPECT_TRUE(english.count("refused.net." + std::to_string(i))) << i;
  static const std::regex use(R"re(\btr\("([a-z_.0-9]+)"[,)])re");
  int found = 0;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(CLIENT_SOURCE)) {
    if (entry.path().extension() != ".cpp") continue;
    const auto source = readFile(entry.path().string());
    for (std::sregex_iterator it(source.begin(), source.end(), use), end; it != end; ++it, ++found)
      EXPECT_TRUE(english.count((*it)[1])) << entry.path() << ": " << (*it)[1];
  }
  EXPECT_GT(found, 100);
}

TEST(Texts, ParsesAndFillsIn) {
  const auto t = Texts::parse("# note\na = 1\\n2 = 3\r\n\nbroken\nb = {1}{0}{0}{7}\n");
  EXPECT_EQ(t.size(), 2u);
  EXPECT_EQ(t.at("a"), "1\n2 = 3");
  EXPECT_EQ(fillIn(t.at("b"), {"x", "{0}"}), "{0}xx{7}");
}

TEST(ClientOrders, PoolFollowsGenerals) {
  auto s = makeGame(6, 1);
  auto& c = s.country(1);
  c.soldiers = c.unassignedSoldiers = 100;
  const int slot = generalSlot(1, 0), enemy = firstNeighbour(s, 1);
  s.general(slot).owner = 1;
  ASSERT_TRUE(orderGeneral({s, 1}, slot, Duty::Attack, enemy));
  ASSERT_TRUE(setArmy({s, 1}, enemy, 70));
  EXPECT_EQ(s.relation(1, enemy).troops, (Troops{24, 23, 23}));
  EXPECT_EQ(soldiersAtHome(s, 1), 30);
  EXPECT_FALSE(setArmy({s, 1}, enemy, 101));
  // His soldiers go home when he leaves the border.
  ASSERT_TRUE(orderGeneral({s, 1}, slot, Duty::Rest, 0));
  EXPECT_EQ(soldiersAtHome(s, 1), 100);
  ASSERT_TRUE(orderGeneral({s, 1}, slot, Duty::Attack, enemy));
  ASSERT_TRUE(setArmy({s, 1}, enemy, 70));
  // The same order again keeps them.
  ASSERT_TRUE(orderGeneral({s, 1}, slot, Duty::Attack, enemy));
  EXPECT_EQ(soldiersAtHome(s, 1), 30);
  ASSERT_TRUE(dismissGeneral({s, 1}, slot));
  EXPECT_EQ(soldiersAtHome(s, 1), 100);
}

TEST(ClientOrders, PayableRecruitsArePaid) {
  for (int wealth : {500, 5000, 40'000}) {
    auto s = makeGame(6, 1);
    auto& c = s.country(1);
    c.money = wealth;
    ASSERT_EQ(apply(s, 1, {OrderType::Sow, {sowable(c)}}), OrderResult::Ok);
    const int n = payableRecruits(s, 1, true);
    ASSERT_GT(n, 0);
    ASSERT_EQ(apply(s, 1, {OrderType::RecruitSoldiers, {n}}), OrderResult::Ok);
    EXPECT_FALSE(forecast(s, 1).unpaidSoldiers) << wealth;
  }
}

TEST(ClientOrders, ForecastMatchesAQuietYear) {
  int unpaid = 0;
  for (std::uint32_t seed = 1; seed <= 40; ++seed) {
    auto s = makeGame(4, 1, seed);
    auto& c = s.country(1);
    c.money = 1000;
    ASSERT_EQ(apply(s, 1, {OrderType::Sow, {sowable(c) / 4}}), OrderResult::Ok);
    ASSERT_EQ(apply(s, 1, {OrderType::RecruitSoldiers, {static_cast<int>(seed % 10)}}), OrderResult::Ok);
    ASSERT_EQ(apply(s, 1, {OrderType::SellGrain, {c.grain}}), OrderResult::Ok);
    c.soldiers += static_cast<int>(seed) * 25;
    c.unassignedSoldiers += static_cast<int>(seed) * 25;
    const auto f = forecast(s, 1);
    unpaid += f.unpaidSoldiers;
    finishTurn(s, 1);
    bool shortage = false;
    for (const auto& e : processYear(s)) {
      if (e.country != 1) continue;
      if (e.type == EventType::GrainHarvested) { EXPECT_EQ(e.values[0], f.grain); }
      if (e.type == EventType::PopulationGrew) { EXPECT_EQ(e.values[0], f.people); }
      shortage |= e.type == EventType::WagesShort;
    }
    EXPECT_EQ(shortage, f.unpaidSoldiers || f.unpaidScientists) << seed;
  }
  EXPECT_GT(unpaid, 0);
  EXPECT_LT(unpaid, 40);
}

// Real years of games between computer players, with some armies as large as their pay allows.
TEST(Outlook, KeepsItsPromises) {
  ScriptLibrary scripts;
  int safe = 0, grain = 0, shortage = 0, helped = 0, later = 0;
  for (std::uint32_t seed = 1; seed <= 6; ++seed) {
    auto s = makeGame(5, 0, seed);
    while (s.outcome == Outcome::Running) {
      beginComputerTurns(s);
      playComputerTurns(s, scripts);
      std::map<int, Outlook> before;
      std::map<int, int> area, soldiers;
      for (int i = 1; i <= s.countryCount; ++i) {
        const auto& c = s.country(i);
        if (!c.alive) continue;
        if ((s.year + i) % 4 == 0) {
          apply(s, i, {OrderType::RecruitSoldiers, {payableRecruits(s, i, true) * ((s.year + i) % 8 == 0 ? 1 : 2)}});
          finishTurn(s, i);
        }
        const auto o = before[i] = outlook(s, i);
        area[i] = c.area;
        soldiers[i] = c.soldiers;
        if (o.wages == Outlook::Wages::FromGrain && o.sellForSafety > 0) {
          auto t = s;
          ASSERT_EQ(apply(t, i, {OrderType::SellGrain, {o.sellForSafety}}), OrderResult::Ok);
          EXPECT_EQ(outlook(t, i).wages, Outlook::Wages::Safe);
        }
        if (o.missing > 0) {
          auto richer = s;
          richer.country(i).money += o.missing;
          EXPECT_NE(outlook(richer, i).wages, Outlook::Wages::Short);
          --richer.country(i).money;
          EXPECT_EQ(outlook(richer, i).wages, Outlook::Wages::Short);
        }
        for (const auto& [n, order] : {std::pair{o.sellingHelps, OrderType::SellGrain}, {o.soldiersLessHelps, OrderType::DismissSoldiers}, {o.scientistsLessHelps, OrderType::DismissScientists}}) {
          if (n == 0) continue;
          auto t = s;
          gatherSoldiers({t, i});
          ASSERT_EQ(apply(t, i, {order, {n}}), OrderResult::Ok);
          EXPECT_NE(outlook(t, i).wages, Outlook::Wages::Short);
          ++helped;
        }
      }
      std::map<int, bool> unpaid;
      for (const auto& e : processYear(s))
        if (e.type == EventType::WagesShort) unpaid[e.country] = true;
      for (const auto& [i, o] : before) {
        if (!s.country(i).alive) continue;
        later += o.shortNextYear;
        if (o.wages == Outlook::Wages::Safe) {
          EXPECT_FALSE(unpaid[i]);
          ++safe;
        } else if (s.country(i).area == area[i]) {
          if (o.wages == Outlook::Wages::FromGrain) {
            EXPECT_FALSE(unpaid[i]);
            ++grain;
          } else if (s.country(i).soldiers == soldiers[i]) {
            EXPECT_TRUE(unpaid[i]);
          }
        }
        shortage += o.wages == Outlook::Wages::Short;
      }
    }
  }
  for (int n : {safe, grain, shortage, helped, later}) EXPECT_GT(n, 0);
}

TEST(ClientOrders, ScientistsForOneYearAreJustEnough) {
  auto s = makeGame(6, 1);
  auto& c = s.country(1);
  for (float value : {1.0f, 1.1f, 1.37f, 2.9f})
    for (int progress : {0, 7, 50}) {
      c.sciences[Scientific].value = value;
      auto& urban = c.sciences[Urban];
      urban.progress = progress;
      urban.scientists = scientistsForDiscovery(c, Urban);
      ASSERT_GT(urban.scientists, 0);
      EXPECT_EQ(yearsToDiscovery(c, Urban), 1);
      EXPECT_GE(workAfterThisYear(c, Urban), urban.needed);
      --urban.scientists;
      EXPECT_EQ(yearsToDiscovery(c, Urban), 2);
      EXPECT_LT(workAfterThisYear(c, Urban), urban.needed);
      // What the bar promises is what the year brings.
      auto next = s;
      const int promised = workAfterThisYear(c, Urban);
      Events events;
      advanceSciences(next.country(1), next.scienceUnit, 1, events);
      EXPECT_EQ(next.country(1).sciences[Urban].progress, promised);
      urban.scientists = 0;
      EXPECT_EQ(yearsToDiscovery(c, Urban), 99);
    }
}

TEST(Session, HumansTakeTurnsAndThenTheYearPasses) {
  const ScriptLibrary library;
  Session s(makeGame(5, 2));
  EXPECT_EQ(s.current, 1);
  EXPECT_EQ(s.endTurn(library), Session::Step::NextPlayer);
  EXPECT_EQ(s.current, 2);
  EXPECT_EQ(s.state.year, 1);
  EXPECT_EQ(s.endTurn(library), Session::Step::NewYear);
  EXPECT_EQ(s.current, 1);
  EXPECT_EQ(s.state.year, 2);
  EXPECT_TRUE(s.scriptErrors.empty());
  EXPECT_FALSE(yearReport(s, 1).empty());
}

TEST(Session, ComputerPlaysForAHuman) {
  const ScriptLibrary library;
  Session s(makeGame(5, 1));
  EXPECT_EQ(s.letComputerPlay(library, "advanced"), "");
  EXPECT_GT(s.state.country(1).sown, 0);
  EXPECT_TRUE(s.state.country(1).script.empty());
  EXPECT_EQ(s.state.country(1).controller, Controller::Human);
  EXPECT_NE(s.letComputerPlay(library, "missing"), "");
}

// Whole games in which humans always pass; every report is written, and saving in any
// year changes nothing.
TEST(Session, WholeGamesWithReportsAndSaves) {
  const ScriptLibrary library;
  int battles = 0, destroyed = 0, over = 0;
  for (std::uint32_t seed = 1; seed <= 4; ++seed) {
    Session s(makeGame(6, 3, seed));
    while (!s.isOver()) {
      ASSERT_EQ(s.letComputerPlay(library, "advanced"), "");
      if (s.state.year % 7 == 0) {
        const auto data = s.save();
        Session copy = Session::load(data);
        ASSERT_EQ(copy.save(), data);
        s = std::move(copy);
      }
      if (s.endTurn(library) == Session::Step::NextPlayer) continue;
      for (int c = 1; c <= 3; ++c) {
        for (const auto& line : yearReport(s, c)) ASSERT_EQ(line.text.find('{'), std::string::npos) << line.text;
        for (const auto& b : ownBattles(s, c)) {
          ++battles;
          ASSERT_TRUE(b.attacker == c || b.defender == c);
          ASSERT_NE(battleSummary(s, b).find(" : "), std::string::npos);
          for (const auto& line : battleReport(s, b)) {
            ASSERT_EQ(line.text.find("battle."), std::string::npos) << line.text;
            ASSERT_EQ(line.text.find("report."), std::string::npos) << line.text;
          }
          const auto curves = battleCurves(s, b);
          ASSERT_GT(curves.attackers.size(), 1u);
          EXPECT_GE(curves.attackers.front(), curves.attackers.back());
          EXPECT_GE(curves.defenders.front(), curves.defenders.back());
        }
      }
      for (const auto& line : battleList(s, 1)) destroyed += line.tone == Tone::Bad;
    }
    ++over;
    EXPECT_EQ(s.current, 0);
    Session copy = Session::load(s.save());
    EXPECT_TRUE(copy.isOver());
  }
  EXPECT_EQ(over, 4);
  EXPECT_GT(battles, 100);
  EXPECT_GT(destroyed, 10);
}

TEST(Session, OthersBattlesStaySecret) {
  Session s(makeGame(6, 2));
  s.events = {{EventType::BattleStarted, 3, 4, 3, 4, {0, 0, 1, 1, 1, 1, 1, 1, 90, 80}},
              {EventType::BattleRound, 3, 4, 0, 0, {5, 1, 1, 3, 2, 90, 80, 1, 0, 0}},
              {EventType::BattleEnded, 3, 4, 0, 0, {0, 0, 1, 3, 0, 9}},
              {EventType::GrainHarvested, 2, 0, 0, 0, {77, 88}}};
  EXPECT_TRUE(ownBattles(s, 1).empty());
  EXPECT_TRUE(yearReport(s, 1).empty());
  EXPECT_EQ(battleList(s, 1).size(), 1u);
  EXPECT_EQ(ownBattles(s, 4).size(), 1u);
}

TEST(Session, AFallenHumanIsNamed) {
  Session s(makeGame(6, 2));
  s.state.country(2).ruler = "Leto";
  s.events = {{EventType::CountryDestroyed, 1, 2, 0, 0, {}}, {EventType::CountryDestroyed, 1, 3, 0, 0, {}}};
  const auto lines = battleList(s, 1);
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_NE(lines[0].text.find("Leto"), std::string::npos);
  EXPECT_EQ(lines[1].text, tr("report.destroyed", countryName(s.state, 3)));
}

TEST(Session, LastBattlesAreTheWinnersOrThoseOfAllHumans) {
  Session s(makeGame(6, 2));
  const auto battle = [&](int a, int b) {
    s.events.push_back({EventType::BattleStarted, a, b, 3, 4, {0, 0, 1, 1, 1, 1, 1, 1, 90, 80}});
    s.events.push_back({EventType::BattleEnded, a, b, 0, 0, {0, 0, 1, 3, 0, 9}});
  };
  battle(3, 2), battle(4, 5), battle(1, 2), battle(3, 1);
  const auto pairs = [&] {
    std::vector<std::pair<int, int>> result;
    for (const auto& b : lastBattles(s)) result.emplace_back(b.attacker, b.defender);
    return result;
  };
  using Pairs = std::vector<std::pair<int, int>>;
  s.current = 2;  // a network game
  EXPECT_EQ(pairs(), (Pairs{{3, 2}, {1, 2}}));
  s.current = 0;
  EXPECT_EQ(pairs(), (Pairs{{3, 2}, {1, 2}, {3, 1}}));
  for (int c = 2; c <= 6; ++c) s.state.country(c).alive = false, s.state.country(c).area = 0;
  s.state.outcome = Outcome::Won;
  EXPECT_EQ(winner(s.state), 1);
  EXPECT_EQ(pairs(), (Pairs{{1, 2}, {3, 1}}));
}

TEST(Session, DamagedSavesAreRefused) {
  const ScriptLibrary library;
  Session s(makeGame(5, 1));
  s.letComputerPlay(library, "advanced");
  s.endTurn(library);
  const auto data = s.save();
  for (std::size_t i = 0; i < data.size(); i += 211) {
    auto bad = data;
    bad[i] = static_cast<char>(bad[i] ^ 0x41);
    EXPECT_THROW(Session::load(bad), SaveError) << i;
    EXPECT_THROW(Session::load(data.substr(0, i)), SaveError) << i;
  }
  // Even with a right checksum, wrong contents must not get through or crash.
  for (std::size_t i = 12; i < data.size(); i += 97) {
    auto bad = data;
    bad[i] = static_cast<char>(bad[i] ^ 0x80);
    const auto sum = crc32(bad.data() + 12, bad.size() - 12);
    for (int k = 0; k < 4; ++k) bad[8 + static_cast<std::size_t>(k)] = static_cast<char>(sum >> (8 * k));
    try {
      const auto loaded = Session::load(bad);
      yearReport(loaded, 1);
      for (const auto& b : ownBattles(loaded, 1)) battleReport(loaded, b), battleSummary(loaded, b), battleCurves(loaded, b);
    } catch (const SaveError&) {
    }
  }
}

TEST(Session, FilesWithForeignNames) {
  TemporaryFile file("-игра.general");
  const Session s(makeGame(5, 1));
  const auto path = file.path.u8string();
  const std::string name(path.begin(), path.end());
  s.saveFile(name);
  EXPECT_EQ(Session::loadFile(name).save(), s.save());
  s.saveFile(name);  // over an older one
  EXPECT_THROW(Session::loadFile(name + "x"), SaveError);
}

TEST(HallOfFame, KeepsTheTenBest) {
  TemporaryFile file(".txt");
  auto s = makeGame(3, 1);
  s.outcome = Outcome::Won;
  s.country(2).alive = s.country(3).alive = false;
  s.country(1).destroyed = 2;
  s.country(1).ruler = "Иван\tGrozny\n";
  HallOfFame hall(file.path.string());
  for (int year = 60; year > 40; --year) {
    s.year = year;
    EXPECT_EQ(hall.add(s), 0);
  }
  EXPECT_EQ(hall.records().size(), HallOfFame::kLongest);
  s.year = 100;
  EXPECT_EQ(hall.add(s), -1);
  const HallOfFame again(file.path.string());
  ASSERT_EQ(again.records().size(), HallOfFame::kLongest);
  EXPECT_EQ(again.records()[0].year, 41);
  EXPECT_EQ(again.records()[0].name, "Иван Grozny ");
  EXPECT_EQ(again.records()[9].score, hall.records()[9].score);
  s.difficulty = Difficulty::Training;
  s.year = 10;
  EXPECT_EQ(hall.add(s), -1);
}

TEST(Settings, SurviveARestart) {
  TemporaryFile file(".txt");
  Settings settings(file.path.string());
  EXPECT_TRUE(settings.flag("hints", true));
  settings.set("hints", false);
  settings.set("folder", "C:\\new\\игры");
  settings.set("width", 1234);
  settings.set("player.1", "Julius Caesar");
  ASSERT_TRUE(settings.write());
  const Settings again(file.path.string());
  EXPECT_FALSE(again.flag("hints", true));
  EXPECT_EQ(again.text("folder", ""), "C:\\new\\игры");
  EXPECT_EQ(again.number("width", 0), 1234);
  EXPECT_EQ(again.text("player.1", ""), "");  // names of players are not kept
}

TEST(Music, PlayersOwnFilesReplaceTheGames) {
  TemporaryFile own("-own"), games("-games");
  const std::vector<std::string> folders{own.path.string(), games.path.string()};
  EXPECT_TRUE(musicFiles(folders).empty());
  std::filesystem::create_directory(games.path);
  for (const char* name : {"2.ogg", "1.ogg", "readme.txt"}) writeFile((games.path / name).string(), "x");
  EXPECT_EQ(musicFiles(folders), (std::vector<std::string>{(games.path / "1.ogg").string(), (games.path / "2.ogg").string()}));
  std::filesystem::create_directory(own.path);
  EXPECT_EQ(musicFiles(folders).size(), 2u);
  writeFile((own.path / "Mine.OGG").string(), "x");
  EXPECT_EQ(musicFiles(folders), std::vector<std::string>{(own.path / "Mine.OGG").string()});
  for (const auto& folder : {own.path, games.path}) std::filesystem::remove_all(folder);
}
