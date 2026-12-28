// Plays complete games between computer players without a user interface.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "ai/script_host.h"
#include "engine/game.h"
#include "engine/save.h"

using namespace general;

namespace {

const char* const kUsage =
    R"(general-cli [options]: computer players against each other

  --games N        number of games (1)
  --seed N         seed of the first game; the others follow (1)
  --width N        map width, 50 to 100 (50)
  --countries N    2 to 20 (6)
  --ai A[,B...]    scripts, given to the countries in turn (advanced)
  --scripts DIR    also load every *.lua file of this folder
  --world SHAPE    square (as in the original) or round
  --die-at-once    generals who are too old die before the others act
  --population     a destroyed country's peasants join the winner
  --original       keep the behaviour of version 4.5h that the port corrects
  --years N        stop each game after N years
  --save FILE      save the state after the last game
  --load FILE      continue a saved game instead of starting new ones
  --verbose        print every year, and what the scripts print
)";

struct Options {
  int games = 1, years = kLastYear;
  GameSetup setup;
  int countries = 6;
  std::vector<std::string> ai{"advanced"};
  std::string scripts, save, load;
  bool verbose = false;
};

struct GameResult {
  int year = 0, winner = 0, personality = 0, failures = 0;
  std::string script, firstError;
};

std::vector<std::string> split(const std::string& text) {
  std::vector<std::string> parts{""};
  for (char ch : text)
    if (ch == ',')
      parts.emplace_back();
    else
      parts.back() += ch;
  return parts;
}

Options parse(int argc, char** argv) {
  Options o;
  o.setup.width = 50;
  const std::vector<std::string> arguments(argv + 1, argv + argc);
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto& name = arguments[i];
    const auto text = [&] {
      if (i + 1 >= arguments.size()) throw std::invalid_argument(name + " needs a value");
      return arguments[++i];
    };
    const auto number = [&](long low, long high) {
      const auto value = text();
      char* end = nullptr;
      const long n = std::strtol(value.c_str(), &end, 10);
      if (value.empty() || *end != '\0' || n < low || n > high)
        throw std::invalid_argument(name + " must be a number from " + std::to_string(low) + " to " + std::to_string(high));
      return static_cast<int>(n);
    };
    if (name == "--games") o.games = number(1, 1'000'000);
    else if (name == "--seed") o.setup.seed = static_cast<std::uint32_t>(number(0, 2'000'000'000));
    else if (name == "--world") {
      const std::string world = text();
      if (world != "round" && world != "square") throw std::invalid_argument("--world is round or square");
      o.setup.round = world == "round";
    } else if (name == "--width") o.setup.width = number(kMinWidth, kMaxWidth);
    else if (name == "--countries") o.countries = number(2, kMaxCountries);
    else if (name == "--years") o.years = number(1, kLastYear);
    else if (name == "--ai") o.ai = split(text());
    else if (name == "--scripts") o.scripts = text();
    else if (name == "--save") o.save = text();
    else if (name == "--load") o.load = text();
    else if (name == "--die-at-once") o.setup.rules.dieAfterMove = false;
    else if (name == "--population") o.setup.rules.populationToWinner = true;
    else if (name == "--original") o.setup.rules.compatibility = Compatibility::original();
    else if (name == "--verbose") o.verbose = true;
    else throw std::invalid_argument("unknown option " + name);
  }
  return o;
}

void printYear(const GameState& s) {
  std::cout << "year " << s.year << ", " << s.alive() << " countries\n";
  for (int c = 1; c <= s.countryCount; ++c) {
    const auto& k = s.country(c);
    if (!k.alive) continue;
    std::cout << "  " << k.name << ": land " << k.area << ", people " << k.population() << ", soldiers " << k.soldiers
              << ", scientists " << k.scientists << ", money " << k.money << ", generals " << s.generalCount(c) << '\n';
  }
}

GameResult play(GameState& state, const Options& o, const ScriptLibrary& library) {
  GameResult result;
  for (int n = 0; n < o.years && state.outcome == Outcome::Running; ++n) {
    if (o.verbose) printYear(state);
    beginComputerTurns(state);
    for (const auto& turn : playComputerTurns(state, library)) {
      if (o.verbose)
        for (const auto& line : turn.log) std::cout << "  [" << state.country(turn.country).name << "] " << line << '\n';
      if (turn.ok()) continue;
      if (result.failures++ == 0)
        result.firstError = "year " + std::to_string(state.year) + ", " + state.country(turn.country).name + ": " + turn.error;
    }
    processYear(state);
  }
  result.year = state.year;
  result.winner = winner(state);
  if (result.winner != 0) {
    result.personality = state.country(result.winner).personality;
    result.script = state.country(result.winner).script;
  }
  return result;
}

GameState start(const Options& o, int game) {
  auto setup = o.setup;
  setup.seed += static_cast<std::uint32_t>(game);
  for (int c = 0; c < o.countries; ++c)
    setup.players.push_back({"Country " + std::to_string(c + 1), Controller::Computer,
                             o.ai[static_cast<std::size_t>(c + game) % o.ai.size()]});
  return newGame(setup);
}

void summarize(const std::vector<GameResult>& results, const Options& o) {
  std::vector<int> years;
  std::array<int, 4> byPersonality{};
  int failures = 0;
  for (const auto& r : results) {
    years.push_back(r.year);
    ++byPersonality[static_cast<std::size_t>(r.personality)];
    failures += r.failures;
  }
  std::sort(years.begin(), years.end());
  const std::size_t n = years.size();
  std::cout << n << " games; last year: median " << (years[(n - 1) / 2] + years[n / 2]) / 2.0 << ", from " << years.front()
            << " to " << years.back() << "\nwins by personality: " << byPersonality[1] << ' ' << byPersonality[2] << ' '
            << byPersonality[3] << "; no winner: " << byPersonality[0] << '\n';
  auto scripts = o.ai;
  std::sort(scripts.begin(), scripts.end());
  scripts.erase(std::unique(scripts.begin(), scripts.end()), scripts.end());
  if (scripts.size() > 1)
    for (const auto& script : scripts)
      std::cout << "wins of " << script << ": "
                << std::count_if(results.begin(), results.end(), [&](const GameResult& r) { return r.script == script; }) << '\n';
  if (failures > 0) {
    std::cout << "failed script turns: " << failures << '\n';
    for (const auto& r : results)
      if (r.failures > 0) {
        std::cout << "first: " << r.firstError << '\n';
        break;
      }
  }
}

int run(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--help") {
      std::cout << kUsage;
      return 0;
    }
  const auto o = parse(argc, argv);
  ScriptLibrary library;
  if (!o.scripts.empty()) library.addFolder(o.scripts);
  for (const auto& script : o.ai)
    if (library.find(script) == nullptr) throw std::invalid_argument("there is no script named " + script);

  if (o.games == 1 || !o.load.empty()) {
    auto state = o.load.empty() ? start(o, 0) : loadGameFile(o.load);
    const auto result = play(state, o, library);
    if (result.failures > 0) std::cout << "failed script turns: " << result.failures << "\nfirst: " << result.firstError << '\n';
    if (state.outcome == Outcome::Running)
      std::cout << "stopped in year " << result.year << '\n';
    else if (result.winner != 0)
      std::cout << state.country(result.winner).name << " (" << result.script << ") won in year " << result.year << '\n';
    else
      std::cout << "no winner by year " << result.year << '\n';
    if (!o.save.empty()) saveGameFile(state, o.save);
    return result.failures > 0 ? 1 : 0;
  }

  // Several games at once; each is independent, so the results do not depend on the threads.
  std::vector<GameResult> results(static_cast<std::size_t>(o.games));
  std::atomic<int> next = 0;
  auto quiet = o;
  quiet.verbose = false;
  std::vector<std::thread> workers;
  const unsigned count = std::min(std::max(1u, std::thread::hardware_concurrency()), static_cast<unsigned>(o.games));
  for (unsigned i = 0; i < count; ++i)
    workers.emplace_back([&] {
      for (int game = next++; game < quiet.games; game = next++) {
        auto state = start(quiet, game);
        results[static_cast<std::size_t>(game)] = play(state, quiet, library);
      }
    });
  for (auto& w : workers) w.join();
  summarize(results, o);
  return std::any_of(results.begin(), results.end(), [](const GameResult& r) { return r.failures > 0; }) ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::cerr << e.what() << "\n\n" << kUsage;
    return 2;
  }
}
