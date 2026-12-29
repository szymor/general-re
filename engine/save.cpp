#include "engine/save.h"

#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>

#include "engine/battle.h"
#include "engine/game.h"
#include "engine/map.h"

namespace general {
namespace {

constexpr char kMagic[] = {'G', 'N', 'R', 'L'};
constexpr std::size_t kHeader = 12, kChecksum = 4, kLargestFile = 16 * 1024 * 1024;

class Writer {
public:
  static constexpr bool loading = false;
  std::string data;

  void raw(std::uint64_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) data.push_back(static_cast<char>(v >> (8 * i)));
  }
  void number(const int& v, int, int) { raw(static_cast<std::uint32_t>(v), 4); }
  void number(const float& v) { raw(std::bit_cast<std::uint32_t>(v), 4); }
  void number(const double& v) { raw(std::bit_cast<std::uint64_t>(v), 8); }
  void text(const std::string& s, std::size_t) {
    raw(s.size(), 4);
    data += s;
  }
};

class Reader {
public:
  static constexpr bool loading = true;
  Reader(const char* data, std::size_t size) : data_(data), size_(size) {}

  std::uint64_t raw(int bytes) {
    need(static_cast<std::size_t>(bytes));
    std::uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= static_cast<std::uint64_t>(static_cast<unsigned char>(data_[at_++])) << (8 * i);
    return v;
  }
  void number(int& v, int low, int high) {
    v = static_cast<int>(static_cast<std::uint32_t>(raw(4)));
    if (v < low || v > high) throw SaveError("the saved game contains an impossible value");
  }
  void number(float& v) {
    v = std::bit_cast<float>(static_cast<std::uint32_t>(raw(4)));
    if (!(v >= 0 && v < 1e9f)) throw SaveError("the saved game contains an impossible value");
  }
  void number(double& v) {
    v = std::bit_cast<double>(raw(8));
    if (!std::isfinite(v)) throw SaveError("the saved game contains an impossible value");
  }
  void text(std::string& s, std::size_t longest) {
    const auto n = static_cast<std::size_t>(raw(4));
    if (n > longest) throw SaveError("the saved game contains a text that is too long");
    need(n);
    s.assign(data_ + at_, n);
    at_ += n;
  }
  bool done() const { return at_ == size_; }

private:
  void need(std::size_t n) const {
    if (n > size_ - at_) throw SaveError("the saved game ends too early");
  }
  const char* data_;
  std::size_t size_, at_ = 0;
};

constexpr int kHuge = 2'000'000'000;

template <class A, class T>
void field(A& a, T& v, int low, int high) {
  int n = 0;
  if constexpr (!A::loading) n = static_cast<int>(v);
  a.number(n, low, high);
  if constexpr (A::loading) v = static_cast<std::remove_cvref_t<T>>(n);
}

// One description of the format for both directions. State is const when writing.
template <class A, class State>
void transfer(A& a, State& s) {
  field(a, s.rules.dieAfterMove, 0, 1);
  field(a, s.rules.populationToWinner, 0, 1);
  field(a, s.rules.compatibility.emptyAttackSwapsArmies, 0, 1);
  field(a, s.rules.compatibility.restNeverEnds, 0, 1);
  field(a, s.rules.compatibility.looseHiring, 0, 1);
  field(a, s.difficulty, 0, 2);
  field(a, s.year, 1, kLastYear);
  field(a, s.saves, 0, kHuge);
  field(a, s.countryCount, 2, kMaxCountries);
  a.number(s.scienceUnit);
  field(a, s.startedWithHumans, 0, 1);
  field(a, s.outcome, 0, 3);
  {
    int low = 0, high = 0;
    if constexpr (!A::loading) low = static_cast<int>(s.rng.seed() & 0xffffu), high = static_cast<int>(s.rng.seed() >> 16);
    a.number(low, 0, 0xffff);
    a.number(high, 0, 0xffff);
    if constexpr (A::loading) s.rng = Rng(static_cast<std::uint32_t>(low) | static_cast<std::uint32_t>(high) << 16);
  }
  const int n = s.countryCount;

  field(a, s.map.width, kMinWidth, kMaxWidth);
  field(a, s.map.round, 0, 1);
  if constexpr (A::loading) {
    s.map.owner.assign(static_cast<std::size_t>(s.map.width * s.map.width), 0);
    s.map.cells.assign(static_cast<std::size_t>(n) + 1, {});
  }
  for (int c = 1; c <= n; ++c) {
    auto& cells = s.map.cells[static_cast<std::size_t>(c)];
    int count = static_cast<int>(cells.size());
    a.number(count, 0, s.map.width * s.map.width);
    if constexpr (A::loading) cells.resize(static_cast<std::size_t>(count));
    for (auto& cell : cells) {
      field(a, cell, 0, s.map.width * s.map.width - 1);
      if constexpr (A::loading) {
        if (s.map.owner[cell] != 0) throw SaveError("the saved map is damaged");
        s.map.owner[cell] = static_cast<std::uint8_t>(c);
      }
    }
  }
  if constexpr (A::loading)
    if (std::find(s.map.owner.begin(), s.map.owner.end(), 0) != s.map.owner.end()) throw SaveError("the saved map is damaged");

  int battles = static_cast<int>(s.battles.size());
  a.number(battles, 0, 1000);
  if constexpr (A::loading) s.battles.resize(static_cast<std::size_t>(battles));
  for (auto& b : s.battles) {
    field(a, b.attacker, 1, n);
    field(a, b.defender, 1, n);
    field(a, b.border, 0, 1);
    field(a, b.prepared, 0, 1);
    field(a, b.result, 0, 2);
    for (auto* v : {&b.attackers, &b.defenders, &b.attackersLeft, &b.defendersLeft, &b.rounds, &b.land}) field(a, *v, 0, kHuge);
    field(a, b.attackerMorale, 0, 100);
    field(a, b.defenderMorale, 0, 100);
  }

  for (int i = 1; i <= n; ++i) {
    auto& c = s.country(i);
    a.text(c.name, 200);
    a.text(c.ruler, kLongestName);
    field(a, c.controller, 0, 1);
    a.text(c.script, 200);
    field(a, c.personality, 1, 3);
    int entries = static_cast<int>(c.memory.size());
    a.number(entries, 0, 1000);
    if constexpr (A::loading) {
      for (int k = 0; k < entries; ++k) {
        std::string key;
        double value = 0;
        a.text(key, 200);
        a.number(value);
        c.memory[key] = value;
      }
    } else {
      for (const auto& [key, value] : c.memory) {
        a.text(key, 200);
        a.number(value);
      }
    }
    field(a, c.alive, 0, 1);
    for (auto* v : {&c.area, &c.landGained, &c.destroyed, &c.timesAttacked, &c.money, &c.grain, &c.sown, &c.peasants,
                    &c.scientists, &c.soldiers, &c.idleScientists, &c.unassignedSoldiers, &c.battleMorale})
      a.number(*v, 0, kHuge);
    for (auto& k : c.sciences) {
      field(a, k.level, 0, 10000);
      a.number(k.value);
      a.number(k.step);
      a.number(k.progress, 0, kHuge);
      a.number(k.needed, 1, kHuge);
      a.number(k.scientists, 0, kHuge);
    }
    for (int j = 1; j <= n; ++j) {
      auto& r = s.relation(i, j);
      for (auto& t : r.troops) a.number(t, 0, kHuge);
      a.number(r.general, 0, kMaxGenerals);
      a.number(r.attitude, 0, 100);
      a.number(r.anger, 0, kHuge);
    }
  }
  for (int slot = 1; slot <= kMaxGenerals; ++slot) {
    auto& g = s.general(slot);
    a.text(g.name, kLongestName);
    a.number(g.owner, 0, n);
    a.number(g.target, 0, n);
    a.number(g.age, 0, 200);
    a.number(g.deathAge, 0, 200);
    a.number(g.speed, 0, 100);
    a.number(g.skill, 0, 100);
    a.number(g.morale, 0, 100);
    a.number(g.grade, 1, 5);
    field(a, g.duty, 0, 3);
  }
  int years = static_cast<int>(s.history.size());
  a.number(years, 0, kLastYear);
  if constexpr (A::loading) s.history.assign(static_cast<std::size_t>(years), std::vector<YearRecord>(static_cast<std::size_t>(n)));
  for (auto& year : s.history)
    for (auto& r : year)
      for (auto* v : {&r.area, &r.soldiers, &r.scientists, &r.money, &r.grain, &r.peasants, &r.harvest, &r.levels[0], &r.levels[1],
                      &r.levels[2], &r.levels[3], &r.levels[4], &r.levels[5]})
        a.number(*v, 0, kHuge);
}

// Relations between the parts that single range checks cannot catch.
void checkConsistency(const GameState& s) {
  const auto require = [](bool ok) {
    if (!ok) throw SaveError("the saved game contradicts itself");
  };
  for (int c = 1; c <= s.countryCount; ++c) {
    const auto& k = s.country(c);
    require(static_cast<std::size_t>(k.area) == s.map.cells[static_cast<std::size_t>(c)].size());
    require(k.alive == (k.area > 0));
    long long soldiers = k.unassignedSoldiers, scientists = k.idleScientists;
    for (int j = 1; j <= s.countryCount; ++j) {
      const auto& r = s.relation(c, j);
      soldiers += static_cast<long long>(r.troops[0]) + r.troops[1] + r.troops[2];
      require(j == c || areNeighbours(s.map, c, j) || (total(r.troops) == 0 && r.general == 0));
      require(r.general == 0 || (s.general(r.general).owner == c && s.general(r.general).target == j));
    }
    for (const auto& x : k.sciences) {
      scientists += x.scientists;
      require(x.value > 0);
    }
    require(soldiers == k.soldiers && scientists == k.scientists);
    require(static_cast<long long>(k.peasants) + k.soldiers + k.scientists < kHuge);
  }
  for (int slot = 1; slot <= kMaxGenerals; ++slot) {
    const auto& g = s.general(slot);
    if (g.owner == 0) continue;
    require((slot - 1) % kMaxCountries + 1 == g.owner);
    require((g.target != 0) == (g.duty == Duty::Defend || g.duty == Duty::Attack));
    require(g.target == 0 || s.relation(g.owner, g.target).general == slot);
    require(g.duty != Duty::Attack || g.target != g.owner);
  }
}

}  // namespace

std::uint32_t crc32(const char* data, std::size_t size) {
  std::uint32_t crc = 0xffffffffu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= static_cast<unsigned char>(data[i]);
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

std::string saveGame(const GameState& state) {
  Writer body;
  transfer(body, state);
  Writer file;
  file.data.assign(kMagic, sizeof kMagic);
  file.raw(kSaveVersion, 4);
  file.raw(body.data.size(), 4);
  file.data += body.data;
  file.raw(crc32(file.data.data(), file.data.size()), 4);
  return file.data;
}

GameState loadGame(const std::string& data) {
  if (data.size() < kHeader + kChecksum || !std::equal(std::begin(kMagic), std::end(kMagic), data.begin()))
    throw SaveError("this is not a saved game");
  if (data.size() > kLargestFile) throw SaveError("the saved game is too large");
  Reader header(data.data() + sizeof kMagic, 8);
  const auto version = header.raw(4), size = header.raw(4);
  if (version != kSaveVersion) throw SaveError("the game was saved by a different version of the program");
  if (size != data.size() - kHeader - kChecksum) throw SaveError("the saved game is incomplete");
  Reader end(data.data() + data.size() - kChecksum, kChecksum);
  if (end.raw(4) != crc32(data.data(), data.size() - kChecksum)) throw SaveError("the saved game is damaged");

  GameState state;
  Reader body(data.data() + kHeader, static_cast<std::size_t>(size));
  transfer(body, state);
  if (!body.done()) throw SaveError("the saved game has unexpected contents");
  checkConsistency(state);
  Events none;
  refreshBorders(state, none);
  return state;
}

void saveGameFile(const GameState& state, const std::string& path) {
  // Write next to the target first, so that a failure never destroys an older save.
  const std::filesystem::path target(path), temporary(path + ".tmp");
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    const auto data = saveGame(state);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    if (!out) throw SaveError("the game could not be saved to " + path);
  }
  std::filesystem::rename(temporary, target);
}

GameState loadGameFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw SaveError("the file " + path + " could not be opened");
  return loadGame(std::string(std::istreambuf_iterator<char>(in), {}));
}

}  // namespace general
