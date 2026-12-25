#include "client/core/session.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "client/core/files.h"
#include "client/core/orders.h"
#include "engine/orders.h"
#include "engine/save.h"

namespace general {
namespace {

// "GNRS", version, checksum of the rest, then the engine's own format and what a client adds.
constexpr char kMagic[] = "GNRS";
constexpr int kVersion = 1;
constexpr std::size_t kHeader = 12;

void put(std::string& out, int v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>(static_cast<std::uint32_t>(v) >> (8 * i)));
}

void put(std::string& out, const std::string& text) {
  put(out, static_cast<int>(text.size()));
  out += text;
}

class Input {
public:
  Input(const std::string& data, std::size_t at) : data_(data), at_(at) {}
  int number(int low, int high) {
    if (data_.size() - at_ < 4) throw SaveError("the saved game ends too early");
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(static_cast<unsigned char>(data_[at_++])) << (8 * i);
    const int n = static_cast<int>(v);
    if (n < low || n > high) throw SaveError("the saved game contains an impossible value");
    return n;
  }
  std::string text(int longest) {
    const auto n = static_cast<std::size_t>(number(0, longest));
    if (data_.size() - at_ < n) throw SaveError("the saved game ends too early");
    at_ += n;
    return data_.substr(at_ - n, n);
  }
  bool done() const { return at_ == data_.size(); }

private:
  const std::string& data_;
  std::size_t at_;
};

}  // namespace

Session::Session(GameState initial) : state(std::move(initial)) {
  if (!isOver()) current = nextHuman(0);
  beginTurn();
}

int Session::nextHuman(int after) const {
  for (int c = after + 1; c <= state.countryCount; ++c)
    if (state.country(c).alive && state.country(c).controller == Controller::Human) return c;
  return 0;
}

int Session::humansLeft() const {
  int n = 0;
  for (int c = nextHuman(0); c != 0; c = nextHuman(c)) ++n;
  return n;
}

std::vector<int> Session::fallenHumans() const {
  std::vector<int> result;
  for (const auto& e : events)
    if (e.type == EventType::CountryDestroyed && state.country(e.other).controller == Controller::Human) result.push_back(e.other);
  return result;
}

void Session::beginTurn() {
  if (current != 0) gatherSoldiers(state, current);
}

Session::Step Session::endTurn(const ScriptLibrary& library) {
  if (isOver()) return Step::GameOver;
  if (current != 0) finishTurn(state, current);
  if (current != 0 && nextHuman(current) != 0) {
    current = nextHuman(current);
    beginTurn();
    return Step::NextPlayer;
  }
  scriptErrors.clear();
  beginComputerTurns(state);
  for (const auto& r : playComputerTurns(state, library))
    if (!r.ok()) scriptErrors.push_back(state.country(r.country).script + ": " + r.error);
  oldOwners = state.map.owner;
  oldNames.clear();
  for (int slot = 1; slot <= kMaxGenerals; ++slot)
    if (!state.general(slot).name.empty()) oldNames[slot] = state.general(slot).name;
  events = processYear(state);
  current = isOver() ? 0 : nextHuman(0);
  beginTurn();
  return isOver() ? Step::GameOver : Step::NewYear;
}

std::string Session::letComputerPlay(const ScriptLibrary& library, const std::string& script) {
  if (current == 0) return {};
  state.country(current).script = script;
  const auto result = playTurn(state, current, library);
  state.country(current).script.clear();
  return result.error;
}

std::string Session::save() const {
  std::string body;
  put(body, saveGame(state));
  put(body, current);
  put(body, static_cast<int>(events.size()));
  for (const auto& e : events) {
    for (int v : {static_cast<int>(e.type), e.country, e.other, e.general, e.enemyGeneral, static_cast<int>(e.values.size())}) put(body, v);
    for (int v : e.values) put(body, v);
  }
  put(body, std::string(oldOwners.begin(), oldOwners.end()));
  put(body, static_cast<int>(oldNames.size()));
  for (const auto& [slot, name] : oldNames) {
    put(body, slot);
    put(body, name);
  }
  std::string out(kMagic, 4);
  put(out, kVersion);
  put(out, static_cast<int>(crc32(body.data(), body.size())));
  return out + body;
}

Session Session::load(const std::string& data) {
  if (data.size() < kHeader || data.compare(0, 4, kMagic) != 0) throw SaveError("this is not a saved game");
  Input header(data, 4);
  if (header.number(INT32_MIN, INT32_MAX) != kVersion) throw SaveError("the game was saved by a different version of the program");
  if (header.number(INT32_MIN, INT32_MAX) != static_cast<int>(crc32(data.data() + kHeader, data.size() - kHeader)))
    throw SaveError("the saved game is damaged");
  Input in(data, kHeader);
  Session s;
  s.state = loadGame(in.text(INT32_MAX));
  const int n = s.state.countryCount;
  const int player = in.number(0, n);
  if (player != 0 && (s.isOver() || !s.state.country(player).alive || s.state.country(player).controller != Controller::Human))
    throw SaveError("the saved game contradicts itself");
  s.current = player;
  s.events.resize(static_cast<std::size_t>(in.number(0, 100'000)));
  for (auto& e : s.events) {
    e.type = static_cast<EventType>(in.number(0, static_cast<int>(EventType::GeneralImproved)));
    e.country = in.number(0, n);
    e.other = in.number(0, n);
    e.general = in.number(0, kNitwit);
    e.enemyGeneral = in.number(0, kNitwit);
    e.values.resize(static_cast<std::size_t>(in.number(0, 16)));
    for (int& v : e.values) v = in.number(INT32_MIN, INT32_MAX);
  }
  const auto owners = in.text(kMaxWidth * kMaxWidth);
  s.oldOwners.assign(owners.begin(), owners.end());
  if (!owners.empty() && owners.size() != s.state.map.owner.size()) throw SaveError("the saved map is damaged");
  for (int owner : s.oldOwners)
    if (owner < 1 || owner > n) throw SaveError("the saved map is damaged");
  for (int k = in.number(0, kMaxGenerals); k > 0; --k) {
    const int slot = in.number(1, kMaxGenerals);
    s.oldNames[slot] = in.text(static_cast<int>(kLongestName));
  }
  if (!in.done()) throw SaveError("the saved game has unexpected contents");
  return s;
}

void Session::saveFile(const std::string& path) const {
  // Written next to the target first, so that a failure cannot destroy an older save.
  const auto target = utf8Path(path);
  auto temporary = target;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary);
    const auto data = save();
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) throw SaveError("the game could not be saved to " + path);
  }
  std::error_code error;
  std::filesystem::rename(temporary, target, error);
  if (error) throw SaveError("the game could not be saved to " + path);
}

Session Session::loadFile(const std::string& path) {
  std::ifstream in(utf8Path(path), std::ios::binary);
  if (!in) throw SaveError("the file " + path + " could not be opened");
  return load(std::string(std::istreambuf_iterator<char>(in), {}));
}

}  // namespace general
