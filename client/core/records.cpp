#include "client/core/records.h"

#include <algorithm>
#include <cstdlib>

#include "client/core/files.h"
#include "client/core/texts.h"

namespace general {
namespace {

std::string oneLine(std::string text) {
  std::replace_if(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
  return text;
}

}  // namespace

// One record per line: numbers separated by tabs, then the name.
HallOfFame::HallOfFame(std::string path) : path_(std::move(path)) {
  const auto data = readFile(path_);
  for (std::size_t at = 0; at < data.size();) {
    const auto end = std::min(data.find('\n', at), data.size());
    const auto line = data.substr(at, end - at);
    at = end + 1;
    Record r;
    int difficulty = 1;
    std::size_t from = 0;
    bool ok = true;
    for (int* v : {&r.score, &r.countries, &r.destroyed, &r.year, &r.levels, &r.saves, &difficulty}) {
      const auto tab = line.find('\t', from);
      if (tab == std::string::npos) {
        ok = false;
        break;
      }
      *v = static_cast<int>(std::strtol(line.substr(from, tab - from).c_str(), nullptr, 10));
      from = tab + 1;
    }
    if (!ok || records_.size() >= kLongest) continue;
    r.difficulty = difficulty == 2 ? Difficulty::Expert : Difficulty::Normal;
    r.name = line.substr(from);
    records_.push_back(r);
  }
}

int HallOfFame::add(const GameState& state) {
  const int c = winner(state);
  if (c == 0 || state.country(c).controller != Controller::Human) return -1;
  Record r;
  r.score = score(state, c);
  if (r.score <= 0) return -1;
  r.name = oneLine(state.country(c).ruler);
  r.countries = state.countryCount;
  r.destroyed = state.country(c).destroyed;
  r.year = state.year;
  for (const auto& s : state.country(c).sciences) r.levels += s.level;
  r.saves = state.saves;
  r.difficulty = state.difficulty;
  const auto place = std::upper_bound(records_.begin(), records_.end(), r, [](const Record& a, const Record& b) { return a.score > b.score; });
  const auto index = place - records_.begin();
  if (static_cast<std::size_t>(index) >= kLongest) return -1;
  records_.insert(place, r);
  if (records_.size() > kLongest) records_.resize(kLongest);
  write();
  return static_cast<int>(index);
}

void HallOfFame::clear() {
  records_.clear();
  write();
}

void HallOfFame::write() const {
  std::string out;
  for (const auto& r : records_) {
    for (int v : {r.score, r.countries, r.destroyed, r.year, r.levels, r.saves, static_cast<int>(r.difficulty)}) out += std::to_string(v) + '\t';
    out += r.name + '\n';
  }
  writeFile(path_, out);
}

Settings::Settings(std::string path) : path_(std::move(path)), values_(Texts::parse(readFile(path_))) {
  // Names of players, which the program used to remember.
  std::erase_if(values_, [](const auto& entry) { return entry.first.starts_with("player."); });
}

std::string Settings::text(const std::string& key, const std::string& other) const {
  const auto it = values_.find(key);
  return it == values_.end() ? other : it->second;
}

int Settings::number(const std::string& key, int other) const {
  const auto it = values_.find(key);
  return it == values_.end() ? other : static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10));
}

void Settings::set(const std::string& key, const std::string& value) { values_[key] = oneLine(value); }

bool Settings::write() const {
  std::string out;
  for (const auto& [key, value] : values_) {
    out += key + " = ";
    for (char c : value) out += c == '\\' ? std::string("\\\\") : std::string(1, c);
    out += '\n';
  }
  return writeFile(path_, out);
}

}  // namespace general
