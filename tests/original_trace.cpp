#include "original_trace.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

#include "engine/battle.h"

namespace general::testing {
namespace {

constexpr std::size_t kCountrySize = 0x370, kGeneralSize = 25;

class Cursor {
public:
  explicit Cursor(const std::string& d) : data_(d) {}
  const char* take(std::size_t n) {
    if (n > data_.size() - at_) throw std::runtime_error("trace file ends too early");
    at_ += n;
    return data_.data() + at_ - n;
  }
  template <class T>
  T get() {
    T v;
    std::memcpy(&v, take(sizeof v), sizeof v);
    return v;
  }
  bool done() const { return at_ == data_.size(); }

private:
  const std::string& data_;
  std::size_t at_ = 0;
};

template <class T>
T at(const char* record, std::size_t offset) {
  T v;
  std::memcpy(&v, record + offset, sizeof v);
  return v;
}
int byteAt(const char* record, std::size_t offset) { return static_cast<unsigned char>(record[offset]); }

GameState readState(Cursor& in, const OriginalTrace& trace, int year) {
  GameState s;
  s.year = year;
  s.countryCount = trace.countries;
  const int discovery = trunc(static_cast<Real>(trace.width * trace.width) / trace.countries / 5);
  s.scienceUnit = static_cast<float>((discovery > 100 ? trunc(static_cast<Real>(discovery) / 3 + 100) : discovery)) / 5;

  for (int i = 1; i <= kMaxCountries; ++i) {
    const char* r = in.take(kCountrySize);
    auto& c = s.country(i);
    c.name = "C" + std::to_string(i);
    c.script = trace.advanced ? "advanced" : "standard";
    c.personality = at<int>(r, 0x8c);
    c.memory["saving"] = byteAt(r, 0x5d);
    c.alive = byteAt(r, 0x54) != 0;
    c.area = at<std::int16_t>(r, 0x38);
    c.landGained = at<std::int16_t>(r, 0x52);
    c.destroyed = byteAt(r, 0x3a);
    c.timesAttacked = at<int>(r, 0x368);
    c.money = at<int>(r, 0x58);
    c.grain = at<int>(r, 0x60);
    c.sown = at<std::int16_t>(r, 0x5e);
    c.peasants = at<int>(r, 0x120);
    c.scientists = at<int>(r, 0x124);
    c.soldiers = at<int>(r, 0x128);
    c.unassignedSoldiers = at<int>(r, 0x12c);
    c.idleScientists = at<int>(r, 0x130);
    for (std::size_t k = 0; k < kSciences; ++k) {
      const char* q = r + 0x90 + 0x18 * k;
      c.sciences[k] = {at<int>(q, 0), at<float>(q, 4), at<float>(q, 8), at<int>(q, 12), at<int>(q, 16), at<int>(q, 20)};
    }
    for (std::size_t j = 1; j <= kMaxCountries; ++j) {
      const char* q = r + 0x118 + 0x1c * j;
      auto& rel = c.relations[j];
      rel.neighbour = byteAt(q, 0) != 0;
      for (std::size_t t = 0; t < 3; ++t) rel.troops[t] = at<int>(q, 4 + 4 * t);
      rel.general = byteAt(q, 0x18);
      rel.attitude = byteAt(r, 0x62 + 2 * j);
      rel.anger = byteAt(r, 0x63 + 2 * j);
    }
  }
  for (int g = 1; g <= kNitwit; ++g) {
    const char* r = in.take(kGeneralSize);
    s.general(g) = {byteAt(r, 0x10), byteAt(r, 0xf),  byteAt(r, 0x11), byteAt(r, 0x12), byteAt(r, 0x13),
                    byteAt(r, 0x14), byteAt(r, 0x15), byteAt(r, 0x16), static_cast<Duty>(byteAt(r, 0x17))};
  }
  s.rng = Rng(in.get<std::uint32_t>());

  s.map.width = trace.width;
  s.map.owner.assign(static_cast<std::size_t>(trace.width * trace.width), 0);
  s.map.cells.assign(static_cast<std::size_t>(trace.countries) + 1, {});
  std::array<std::uint16_t, kMaxCountries> sizes{};
  for (auto& n : sizes) n = in.get<std::uint16_t>();
  for (int c = 1; c <= trace.countries; ++c)
    for (int k = 0; k < sizes[static_cast<std::size_t>(c - 1)]; ++k) {
      const int packed = in.get<std::uint16_t>();
      const int cell = (packed >> 8) * trace.width + (packed & 0xff);
      s.map.cells[static_cast<std::size_t>(c)].push_back(static_cast<std::uint16_t>(cell));
      s.map.owner[static_cast<std::size_t>(cell)] = static_cast<std::uint8_t>(c);
    }
  return s;
}

}  // namespace

OriginalTrace readTrace(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("cannot open " + path);
  const std::string data(std::istreambuf_iterator<char>(file), {});
  Cursor in(data);
  if (in.get<int>() != 0x54524345) throw std::runtime_error(path + " is not a trace");
  OriginalTrace t;
  t.width = in.get<int>();
  t.countries = in.get<int>();
  t.advanced = in.get<int>() != 0;
  // The file does not record the options, its name does.
  Rules rules;
  rules.compatibility = Compatibility::original();
  const auto name = std::filesystem::path(path).filename().string();
  rules.dieAfterMove = name.find("at-once") == std::string::npos;
  rules.populationToWinner = name.find("population") != std::string::npos;
  while (!in.done()) {
    OriginalYear y;
    y.year = in.get<int>();
    y.start = readState(in, t, y.year);
    y.afterOrders = readState(in, t, y.year);
    y.afterGenerals = readState(in, t, y.year);
    y.afterEconomy = readState(in, t, y.year);
    for (auto* s : {&y.start, &y.afterOrders, &y.afterGenerals, &y.afterEconomy}) s->rules = rules;
    t.years.push_back(std::move(y));
  }
  return t;
}

std::vector<std::string> traceFiles(const std::string& testData) {
  std::vector<std::string> files;
  std::vector<std::string> folders{testData};
  if (const char* extra = std::getenv("GENERAL_TRACES")) folders.emplace_back(extra);
  for (const auto& folder : folders)
    if (std::filesystem::is_directory(folder))
      for (const auto& f : std::filesystem::directory_iterator(folder))
        if (f.path().extension() == ".trace") files.push_back(f.path().string());
  std::sort(files.begin(), files.end());
  return files;
}

std::vector<std::string> differences(const GameState& a, const GameState& b, const CompareOptions& options) {
  std::vector<std::string> out;
  const auto check = [&](const std::string& what, auto x, auto y) {
    if (x == y) return;
    std::ostringstream s;
    s << what << ": expected " << x << ", got " << y;
    out.push_back(s.str());
  };
  static const char* const science[] = {"urban", "demographic", "agrarian", "financial", "military", "scientific"};
  if (options.seed) check("random seed", a.rng.seed(), b.rng.seed());
  for (int i = 1; i <= a.countryCount; ++i) {
    const auto &p = a.country(i), &q = b.country(i);
    const std::string n = "country " + std::to_string(i) + " ";
    check(n + "alive", p.alive, q.alive);
    if (!p.alive || !q.alive) continue;
    check(n + "area", p.area, q.area);
    check(n + "land gained", p.landGained, q.landGained);
    check(n + "destroyed", p.destroyed, q.destroyed);
    check(n + "times attacked", p.timesAttacked, q.timesAttacked);
    check(n + "money", p.money, q.money);
    check(n + "grain", p.grain, q.grain);
    check(n + "sown", p.sown, q.sown);
    check(n + "peasants", p.peasants, q.peasants);
    check(n + "scientists", p.scientists, q.scientists);
    check(n + "soldiers", p.soldiers, q.soldiers);
    check(n + "unassigned soldiers", p.unassignedSoldiers, q.unassignedSoldiers);
    check(n + "idle scientists", p.idleScientists, q.idleScientists);
    if (options.memory) {
      const auto saving = [](const Country& c) { auto it = c.memory.find("saving"); return it == c.memory.end() ? 0.0 : it->second; };
      check(n + "saving", saving(p), saving(q));
    }
    for (std::size_t k = 0; k < kSciences; ++k) {
      const auto &x = p.sciences[k], &y = q.sciences[k];
      const std::string m = n + science[k] + " ";
      check(m + "level", x.level, y.level);
      check(m + "value", x.value, y.value);
      check(m + "progress", x.progress, y.progress);
      check(m + "needed", x.needed, y.needed);
      check(m + "scientists", x.scientists, y.scientists);
    }
    for (int j = 1; j <= a.countryCount; ++j) {
      const auto &x = a.relation(i, j), &y = b.relation(i, j);
      const std::string m = n + "to " + std::to_string(j) + " ";
      check(m + "neighbour", x.neighbour, y.neighbour);
      for (std::size_t t = 0; t < 3; ++t) check(m + "troops " + std::to_string(t), x.troops[t], y.troops[t]);
      check(m + "general", x.general, y.general);
      if (a.country(j).alive) {
        check(m + "attitude", x.attitude, y.attitude);
        check(m + "anger", x.anger, y.anger);
      }
    }
  }
  for (int g = 1; g <= kMaxGenerals; ++g) {
    const auto &x = a.general(g), &y = b.general(g);
    if (x.owner != 0 && !a.country(x.owner).alive) continue;
    const std::string n = "general " + std::to_string(g) + " ";
    if (y.owner != 0 && !b.country(y.owner).alive) continue;
    check(n + "owner", x.owner, y.owner);
    if (options.deathAges) check(n + "death age", x.deathAge, y.deathAge);
    if (x.owner == 0 || y.owner == 0) continue;
    check(n + "target", x.target, y.target);
    check(n + "age", x.age, y.age);
    check(n + "speed", x.speed, y.speed);
    check(n + "skill", x.skill, y.skill);
    check(n + "morale", x.morale, y.morale);
    check(n + "grade", x.grade, y.grade);
    check(n + "duty", static_cast<int>(x.duty), static_cast<int>(y.duty));
  }
  int cells = 0;
  for (std::size_t i = 0; i < a.map.owner.size(); ++i) cells += a.map.owner[i] != b.map.owner[i];
  check("cells with another owner", 0, cells);
  return out;
}

}  // namespace general::testing
