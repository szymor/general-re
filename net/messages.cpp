#include "net/messages.h"

#include <algorithm>

#include "engine/map.h"
#include "engine/save.h"
#include "net/wire.h"

namespace general::net {
namespace {

constexpr int kHuge = 2'000'000'000;

template <class A, class M> void transfer(A& a, M& m);

template <class A, class T>
void options(A& a, T& o) {
  a.text(o.name, kLongestRoomName);
  number(a, o.players, 1, kMaxCountries);
  number(a, o.width, 50, 100);
  flag(a, o.round);
  number(a, o.countries, 2, kMaxCountries);
  for (auto* v : {&o.randomCount, &o.notNeighbours, &o.notInCorner, &o.threeNeighbours, &o.dieAfterMove, &o.populationToWinner, &o.showCountries}) flag(a, *v);
  number(a, o.minutes, 0, kMostMinutes);
  a.text(o.script, kLongestScript);
}

template <class A, class T>
void command(A& a, T& c) {
  int type = 0;
  if constexpr (!A::reading) type = c.general != 0 ? kOrderTypes : static_cast<int>(c.order.type);
  number(a, type, 0, kOrderTypes);
  if (type == kOrderTypes) {
    number(a, c.general, 1, kMaxGenerals);
    a.text(c.name, kLongestName);
    return;
  }
  if constexpr (A::reading) c.order.type = static_cast<OrderType>(type);
  for (auto& v : c.order.args) number(a, v, -kHuge, kHuge);
}

// What an order can change: one description for the view and the checksum.
template <class A, class S>
void ownCountry(A& a, S& s, int me) {
  auto& c = s.country(me);
  for (auto* v : {&c.money, &c.grain, &c.sown, &c.peasants, &c.scientists, &c.soldiers, &c.idleScientists, &c.unassignedSoldiers}) number(a, *v, 0, kHuge);
  for (auto& k : c.sciences) number(a, k.scientists, 0, kHuge);
  for (int j = 1; j <= s.countryCount; ++j) {
    auto& r = s.relation(me, j);
    for (auto& t : r.troops) number(a, t, 0, kHuge);
    number(a, r.general, 0, kMaxGenerals);
  }
  for (int i = 0; i < kGeneralsPerCountry; ++i) {
    auto& g = s.general(generalSlot(me, i));
    bool hired = false;
    if constexpr (!A::reading) hired = g.owner == me;
    flag(a, hired);
    if (!hired) continue;
    if constexpr (A::reading) g.owner = me;
    number(a, g.target, 0, s.countryCount);
    number(a, g.age, 0, 200);
    number(a, g.speed, 0, 100);
    number(a, g.skill, 0, 100);
    number(a, g.morale, 0, 100);
    number(a, g.grade, 1, 5);
    number(a, g.duty, 0, 3);
    a.text(g.name, kLongestName);
  }
}

// A map as runs of cells with the same owner.
template <class A, class Owners>
void owners(A& a, Owners& cells, int width, int countries) {
  const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(width);
  if constexpr (A::reading) {
    cells.clear();
    cells.reserve(size);
    while (cells.size() < size) {
      int owner = 0, run = 0;
      number(a, owner, 0, countries);
      number(a, run, 1, 255);
      if (cells.size() + static_cast<std::size_t>(run) > size) throw WireError("the map is too large");
      cells.insert(cells.end(), static_cast<std::size_t>(run), static_cast<std::uint8_t>(owner));
    }
  } else {
    for (std::size_t i = 0; i < size;) {
      int run = 1;
      while (run < 255 && i + static_cast<std::size_t>(run) < size && cells[i + static_cast<std::size_t>(run)] == cells[i]) ++run;
      number(a, cells[i], 0, countries);
      number(a, run, 1, 255);
      i += static_cast<std::size_t>(run);
    }
  }
}

template <class A, class T>
void nameTable(A& a, T& names) {
  int n = static_cast<int>(names.size());
  number(a, n, 0, kMaxGenerals);
  if constexpr (A::reading) {
    for (; n > 0; --n) {
      int slot = 0;
      number(a, slot, 1, kMaxGenerals);
      a.text(names[slot], kLongestName);
    }
  } else {
    for (const auto& [slot, name] : names) {
      number(a, slot, 1, kMaxGenerals);
      a.text(name, kLongestName);
    }
  }
}

template <class A, class T>
void event(A& a, T& e, int countries) {
  number(a, e.type, 0, static_cast<int>(EventType::GeneralImproved));
  number(a, e.country, 0, countries);
  number(a, e.other, 0, countries);
  number(a, e.general, 0, kNitwit);
  number(a, e.enemyGeneral, 0, kNitwit);
  list(a, e.values, 16, [&](auto& v) { number(a, v, -kHuge, kHuge); });
}

template <class A, class V>
void transferView(A& a, V& v) {
  auto& s = v.state;
  number(a, s.countryCount, 2, kMaxCountries);
  const int n = s.countryCount;
  number(a, v.viewer, 1, n);
  const int me = v.viewer;
  word(a, v.lastOrder);
  number(a, s.year, 1, kLastYear);
  number(a, s.outcome, 0, 3);
  flag(a, s.rules.dieAfterMove);
  flag(a, s.rules.populationToWinner);
  real(a, s.scienceUnit);
  number(a, s.map.width, 50, 100);
  flag(a, s.map.round);
  owners(a, s.map.owner, s.map.width, n);
  if constexpr (A::reading) {
    rebuildCells(s.map, n);
    s.startedWithHumans = true;
  }
  for (int c = 1; c <= n; ++c) {
    auto& k = s.country(c);
    a.text(k.name, kLongestName);
    a.text(k.ruler, kLongestName);
    number(a, k.controller, 0, 1);
    flag(a, k.alive);
    number(a, k.destroyed, 0, kMaxCountries);
    if constexpr (A::reading) k.area = static_cast<int>(s.map.cells[static_cast<std::size_t>(c)].size());
    if (c == me) continue;
    auto& neighbour = s.relation(me, c).neighbour;
    flag(a, neighbour);
    if (!neighbour) continue;
    number(a, k.peasants, 0, kHuge);
    number(a, s.relation(c, me).attitude, 0, 100);
  }
  auto& own = s.country(me);
  number(a, own.landGained, 0, 10000);
  number(a, own.timesAttacked, 0, kHuge);
  for (auto& k : own.sciences) {
    number(a, k.level, 0, 10000);
    real(a, k.value);
    real(a, k.step);
    number(a, k.progress, 0, kHuge);
    number(a, k.needed, 1, kHuge);
  }
  ownCountry(a, s, me);
  list(a, v.events, 60000, [&](auto& e) { event(a, e, n); });
  bool old = !v.oldOwners.empty();
  flag(a, old);
  if (old) owners(a, v.oldOwners, s.map.width, n);
  nameTable(a, v.oldNames);
}

template <class A, class W>
void year(A& a, W& w) {
  const int n = w.state.countryCount;
  list(a, w.events, 60000, [&](auto& e) { event(a, e, n); });
  bool old = !w.oldOwners.empty();
  flag(a, old);
  if (old) owners(a, w.oldOwners, w.state.map.width, n);
  nameTable(a, w.oldNames);
  for (auto& sight : w.oldSight) word(a, sight);
}

template <class A, class T>
void result(A& a, T& s) {
  number(a, s.countryCount, 2, kMaxCountries);
  number(a, s.year, 1, kLastYear);
  number(a, s.outcome, 0, 3);
  number(a, s.map.width, 50, 100);
  flag(a, s.map.round);
  owners(a, s.map.owner, s.map.width, s.countryCount);
  for (int c = 1; c <= s.countryCount; ++c) {
    auto& k = s.country(c);
    a.text(k.name, kLongestName);
    a.text(k.ruler, kLongestName);
    number(a, k.controller, 0, 1);
    flag(a, k.alive);
    number(a, k.destroyed, 0, kMaxCountries);
    for (auto& x : k.sciences) number(a, x.level, 0, 10000);
  }
  list(a, s.history, kLastYear, [&](auto& year) {
    if constexpr (A::reading) year.resize(static_cast<std::size_t>(s.countryCount));
    for (auto& r : year) {
      for (auto* v : {&r.area, &r.soldiers, &r.scientists, &r.money, &r.grain, &r.peasants, &r.harvest}) number(a, *v, 0, kHuge);
      for (auto& level : r.levels) number(a, level, 0, 10000);
    }
  });
}

template <class A, class M>
void transfer(A& a, M& m) {
  using T = std::remove_const_t<M>;
  if constexpr (std::is_same_v<T, Hello>) {
    number(a, m.version, 0, 0xffff);
    a.text(m.program, 60);
  } else if constexpr (std::is_same_v<T, CreateRoom>) {
    a.text(m.nickname, kLongestNickname);
    a.text(m.password, kLongestPassword);
    options(a, m.options);
  } else if constexpr (std::is_same_v<T, JoinRoom>) {
    word(a, m.room);
    a.text(m.nickname, kLongestNickname);
    a.text(m.password, kLongestPassword);
  } else if constexpr (std::is_same_v<T, Rejoin>) {
    word(a, m.room);
    a.bytes(m.token, kTokenBytes);
  } else if constexpr (std::is_same_v<T, Ready>) {
    flag(a, m.ready);
  } else if constexpr (std::is_same_v<T, SetOptions>) {
    options(a, m.options);
  } else if constexpr (std::is_same_v<T, RemovePlayer>) {
    number(a, m.player, 0, 0xffff);
  } else if constexpr (std::is_same_v<T, SetTurnLength>) {
    number(a, m.minutes, 0, kMostMinutes);
  } else if constexpr (std::is_same_v<T, Orders>) {
    number(a, m.year, 1, kLastYear);
    word(a, m.first);
    list(a, m.commands, kMostCommands, [&](auto& c) { command(a, c); });
  } else if constexpr (std::is_same_v<T, EndTurn>) {
    number(a, m.year, 1, kLastYear);
    flag(a, m.finished);
  } else if constexpr (std::is_same_v<T, Pass>) {
    number(a, m.year, 1, kLastYear);
  } else if constexpr (std::is_same_v<T, Chat>) {
    a.text(m.text, kLongestChat);
  } else if constexpr (std::is_same_v<T, Welcome>) {
    number(a, m.version, 0, 0xffff);
    a.text(m.name, 100);
    a.text(m.message, 1000);
    list(a, m.scripts, kMostScripts, [&](auto& s) { a.text(s, kLongestScript); });
  } else if constexpr (std::is_same_v<T, Refused>) {
    number(a, m.request, 0, 255);
    number(a, m.reason, 0, kReasons - 1);
  } else if constexpr (std::is_same_v<T, RoomList>) {
    list(a, m.rooms, kMostRooms, [&](auto& r) {
      word(a, r.room);
      a.text(r.name, kLongestRoomName);
      number(a, r.phase, 0, 2);
      flag(a, r.password);
      number(a, r.year, 1, kLastYear);
      number(a, r.players, 0, kMaxCountries);
      number(a, r.places, 1, kMaxCountries);
      number(a, r.width, 50, 100);
      number(a, r.countries, 0, kMaxCountries);
      number(a, r.minutes, 0, kMostMinutes);
    });
  } else if constexpr (std::is_same_v<T, Joined>) {
    word(a, m.room);
    number(a, m.player, 1, 0xffff);
    a.bytes(m.token, kTokenBytes);
  } else if constexpr (std::is_same_v<T, RoomState>) {
    options(a, m.options);
    number(a, m.phase, 0, 2);
    number(a, m.host, 0, 0xffff);
    list(a, m.players, kMaxCountries, [&](auto& p) {
      number(a, p.id, 1, 0xffff);
      number(a, p.country, 0, kMaxCountries);
      a.text(p.name, kLongestNickname);
      flag(a, p.ready);
      flag(a, p.connected);
    });
  } else if constexpr (std::is_same_v<T, OrdersDone>) {
    word(a, m.last);
    word(a, m.checksum);
  } else if constexpr (std::is_same_v<T, TurnState>) {
    number(a, m.year, 1, kLastYear);
    flag(a, m.limited);
    flag(a, m.paused);
    flag(a, m.processing);
    number(a, m.seconds, 0, 0xffff);
    list(a, m.finished, kMaxCountries, [&](auto& p) { number(a, p, 1, 0xffff); });
  } else if constexpr (std::is_same_v<T, ChatLine>) {
    number(a, m.player, 0, 0xffff);
    a.text(m.sender, kLongestNickname);
    a.text(m.text, kLongestChat);
  } else if constexpr (std::is_same_v<T, GameOver>) {
    flag(a, m.stopped);
    result(a, m.state);
  } else if constexpr (std::is_same_v<T, Closing>) {
    number(a, m.reason, 0, kReasons - 1);
  } else {
    static_assert(std::is_empty_v<T>, "this message is not described");
  }
}

}  // namespace

bool RoomOptions::valid() const {
  return !name.empty() && isCleanText(name) && name.size() <= kLongestRoomName && players >= 1 && players <= (randomCount ? 10 : countries) &&
         width >= 50 && width <= 100 && countries >= 2 && countries <= kMaxCountries && minutes >= 0 && minutes <= kMostMinutes;
}

std::string encode(Kind kind, const std::string& content) {
  Out out;
  out.raw(static_cast<std::uint32_t>(content.size() + 1), 4);
  out.raw(static_cast<std::uint32_t>(kind), 1);
  return out.data + content;
}

template <class M>
std::string encode(const M& message) {
  Out out;
  transfer(out, message);
  return encode(M::kind, out.data);
}

std::string encode(const View& view) {
  Out out;
  transferView(out, view);
  return encode(Kind::View, out.data);
}

template <class M>
M decode(std::string_view content) {
  In in(content);
  M message;
  transfer(in, message);
  in.end();
  return message;
}

View decodeView(std::string_view content) {
  In in(content);
  View view;
  transferView(in, view);
  in.end();
  return view;
}

#define GENERAL_MESSAGE(M)                 \
  template std::string encode(const M&);   \
  template M decode<M>(std::string_view);
GENERAL_MESSAGE(Hello)
GENERAL_MESSAGE(ListRooms)
GENERAL_MESSAGE(CreateRoom)
GENERAL_MESSAGE(JoinRoom)
GENERAL_MESSAGE(Rejoin)
GENERAL_MESSAGE(LeaveRoom)
GENERAL_MESSAGE(Ready)
GENERAL_MESSAGE(SetOptions)
GENERAL_MESSAGE(StartGame)
GENERAL_MESSAGE(RemovePlayer)
GENERAL_MESSAGE(SetTurnLength)
GENERAL_MESSAGE(EndGame)
GENERAL_MESSAGE(Orders)
GENERAL_MESSAGE(EndTurn)
GENERAL_MESSAGE(Pass)
GENERAL_MESSAGE(Chat)
GENERAL_MESSAGE(RequestView)
GENERAL_MESSAGE(Welcome)
GENERAL_MESSAGE(Refused)
GENERAL_MESSAGE(RoomList)
GENERAL_MESSAGE(Joined)
GENERAL_MESSAGE(RoomState)
GENERAL_MESSAGE(OrdersDone)
GENERAL_MESSAGE(TurnState)
GENERAL_MESSAGE(ChatLine)
GENERAL_MESSAGE(GameOver)
GENERAL_MESSAGE(Closing)
#undef GENERAL_MESSAGE

std::uint32_t ownChecksum(const GameState& state, int country) {
  Out out;
  ownCountry(out, state, country);
  return crc32(out.data.data(), out.data.size());
}

void saveYear(Out& out, const World& world) { year(out, world); }
void loadYear(In& in, World& world) { year(in, world); }

int letters(const std::string& text) {
  return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xc0) != 0x80; }));
}

}  // namespace general::net
