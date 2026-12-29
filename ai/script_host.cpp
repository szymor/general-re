#include "ai/script_host.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>

#include <lua.hpp>

#include "engine/battle.h"
#include "engine/economy.h"
#include "engine/game.h"
#include "engine/orders.h"
#include "engine/tables.h"

namespace general {

std::map<std::string, std::string> embeddedScripts();

namespace {

constexpr int kHookInterval = 1000;
constexpr std::size_t kLogLines = 200, kLogLineLength = 500, kMemoryEntries = 200, kMemoryKeyLength = 64;
const char* const kScienceNames[] = {"urban", "demographic", "agrarian", "financial", "military", "scientific"};
const char* const kDutyNames[] = {"defend", "attack", "rest", "study"};
const char* const kTroopNames[] = {"knights", "archers", "cavalry"};

// Everything a running script is connected to. Lua code can only reach it through the
// functions below; none of them gives access to files, the network or other countries' secrets.
struct Host {
  GameState& state;
  const int country;
  const ScriptLibrary& library;
  const ScriptLimits limits;
  std::size_t used = 0;
  long long instructions = 0;
  std::vector<std::string> log;
  std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();

  Country& own() { return state.country(country); }
};

Host& host(lua_State* L) { return **static_cast<Host**>(lua_getextraspace(L)); }

void* allocate(void* data, void* block, std::size_t oldSize, std::size_t newSize) {
  auto& h = *static_cast<Host*>(data);
  if (block == nullptr) oldSize = 0;
  if (newSize == 0) {
    std::free(block);
    h.used -= oldSize;
    return nullptr;
  }
  if (newSize > oldSize && h.used + (newSize - oldSize) > h.limits.memory) return nullptr;
  void* moved = std::realloc(block, newSize);
  if (moved != nullptr) h.used += newSize - oldSize;
  return moved;
}

void countInstructions(lua_State* L, lua_Debug*) {
  auto& h = host(L);
  h.instructions += kHookInterval;
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - h.started;
  if (h.instructions > h.limits.instructions || elapsed.count() > h.limits.seconds) luaL_error(L, "the script ran for too long");
}

void set(lua_State* L, const char* key, int v) {
  lua_pushinteger(L, v);
  lua_setfield(L, -2, key);
}
void set(lua_State* L, const char* key, double v) {
  lua_pushnumber(L, v);
  lua_setfield(L, -2, key);
}
void set(lua_State* L, const char* key, const char* v) {
  lua_pushstring(L, v);
  lua_setfield(L, -2, key);
}

int argument(lua_State* L, int index) {
  const lua_Integer v = luaL_checkinteger(L, index);
  luaL_argcheck(L, v >= -2147483647 && v <= 2147483647, index, "number too large");
  return static_cast<int>(v);
}

int option(lua_State* L, int index, const char* const* names, int count) {
  const std::string name = luaL_checkstring(L, index);
  for (int i = 0; i < count; ++i)
    if (name == names[i]) return i;
  return -1;
}

// --- Looking ---

int ownCountry(lua_State* L) {
  auto& h = host(L);
  const auto& c = h.own();
  lua_createtable(L, 0, 20);
  set(L, "id", h.country);
  set(L, "personality", c.personality);
  set(L, "area", c.area);
  set(L, "population", c.population());
  set(L, "peasants", c.peasants);
  set(L, "scientists", c.scientists);
  set(L, "soldiers", c.soldiers);
  set(L, "idle_scientists", c.idleScientists);
  set(L, "unassigned_soldiers", c.unassignedSoldiers);
  set(L, "money", c.money);
  set(L, "grain", c.grain);
  set(L, "sown", c.sown);
  set(L, "sowable", sowable(c));
  set(L, "land_gained", c.landGained);
  set(L, "destroyed", c.destroyed);
  set(L, "times_attacked", c.timesAttacked);
  set(L, "max_generals", maxGenerals(h.state, h.country));
  lua_createtable(L, 0, kSciences);
  for (std::size_t k = 0; k < kSciences; ++k) {
    const auto& s = c.sciences[k];
    lua_createtable(L, 0, 5);
    set(L, "level", s.level);
    set(L, "value", static_cast<double>(s.value));
    set(L, "progress", s.progress);
    set(L, "needed", s.needed);
    set(L, "scientists", s.scientists);
    lua_setfield(L, -2, kScienceNames[k]);
  }
  lua_setfield(L, -2, "sciences");
  return 1;
}

int neighbours(lua_State* L) {
  auto& h = host(L);
  lua_newtable(L);
  int n = 0;
  for (int j = 1; j <= h.state.countryCount; ++j) {
    const auto& r = h.state.relation(h.country, j);
    if (!r.neighbour) continue;
    const auto& c = h.state.country(j);
    lua_createtable(L, 0, 9);
    set(L, "id", j);
    set(L, "area", c.area);
    set(L, "population", c.population());
    set(L, "strength", relativeStrength(h.state, j, h.country));
    set(L, "borders", openBorders(h.state, j));
    set(L, "destroyed", c.destroyed);
    set(L, "times_attacked", c.timesAttacked);
    set(L, "attitude", r.attitude);
    set(L, "anger", r.anger);
    lua_rawseti(L, -2, ++n);
  }
  return 1;
}

int generals(lua_State* L) {
  auto& h = host(L);
  lua_newtable(L);
  int n = 0;
  for (int i = 0; i < kGeneralsPerCountry; ++i) {
    const int slot = generalSlot(h.country, i);
    const auto& g = h.state.general(slot);
    if (g.owner != h.country) continue;
    lua_createtable(L, 0, 8);
    set(L, "id", slot);
    set(L, "age", g.age);
    set(L, "speed", g.speed);
    set(L, "skill", g.skill);
    set(L, "morale", g.morale);
    set(L, "grade", g.grade);
    set(L, "duty", kDutyNames[static_cast<int>(g.duty)]);
    set(L, "target", g.target);
    lua_rawseti(L, -2, ++n);
  }
  return 1;
}

// Last year's battles. As for humans, only the two sides know more than who fought.
int battles(lua_State* L) {
  auto& h = host(L);
  lua_newtable(L);
  int n = 0;
  for (const auto& b : h.state.battles) {
    lua_createtable(L, 0, 14);
    set(L, "attacker", b.attacker);
    set(L, "defender", b.defender);
    if (b.attacker == h.country || b.defender == h.country) {
      static const char* const results[] = {"attacker won", "defender won", "draw"};
      set(L, "result", results[b.result]);
      set(L, "border", static_cast<int>(b.border));
      set(L, "prepared", static_cast<int>(b.prepared));
      set(L, "attackers", b.attackers);
      set(L, "defenders", b.defenders);
      set(L, "attackers_left", b.attackersLeft);
      set(L, "defenders_left", b.defendersLeft);
      set(L, "attacker_morale", b.attackerMorale);
      set(L, "defender_morale", b.defenderMorale);
      set(L, "rounds", b.rounds);
      set(L, "land", b.land);
    }
    lua_rawseti(L, -2, ++n);
  }
  return 1;
}

int troops(lua_State* L) {
  auto& h = host(L);
  const int target = argument(L, 1);
  Troops t{};
  if (target >= 1 && target <= h.state.countryCount) t = h.state.relation(h.country, target).troops;
  for (int n : t) lua_pushinteger(L, n);
  return 3;
}

int scientistWagesOf(lua_State* L) {
  const int n = argument(L, 1);
  luaL_argcheck(L, n <= kMaxScientists, 1, "more than a country may have");
  lua_pushinteger(L, scientistWages(n));
  return 1;
}
int soldierWagesOf(lua_State* L) {
  const int n = argument(L, 1);
  luaL_argcheck(L, n <= kMaxSoldiers, 1, "more than a country may have");
  lua_pushinteger(L, soldierWages(n));
  return 1;
}

int priceOfGeneral(lua_State* L) {
  auto& h = host(L);
  const int age = argument(L, 1), skill = argument(L, 2), grade = argument(L, 3), speed = argument(L, 4);
  const auto l = hiringLimits(h.state.rules);
  luaL_argcheck(L, age >= l.minAge && age <= l.maxAge, 1, "age out of range");
  luaL_argcheck(L, skill >= l.minSkill && skill <= l.maxSkill, 2, "skill out of range");
  luaL_argcheck(L, grade >= l.minGrade && grade <= l.maxGrade, 3, "grade out of range");
  luaL_argcheck(L, speed >= l.minSpeed && speed <= l.maxSpeed, 4, "speed out of range");
  lua_pushinteger(L, generalPrice(h.state.map.width, h.state.countryCount, age, skill, grade, speed));
  return 1;
}

// --- Orders: return true, or nil and the reason ---

int give(lua_State* L, const Order& order) {
  static const char* const reasons[] = {"ok",
                                        "invalid order",
                                        "not playing",
                                        "not enough money",
                                        "not enough grain",
                                        "not enough land",
                                        "not enough people",
                                        "limit reached",
                                        "not a neighbour"};
  auto& h = host(L);
  const auto result = apply(h.state, h.country, order);
  if (result == OrderResult::Ok) {
    lua_pushboolean(L, 1);
    return 1;
  }
  lua_pushnil(L);
  lua_pushstring(L, reasons[static_cast<int>(result)]);
  return 2;
}

template <OrderType type>
int amountOrder(lua_State* L) {
  return give(L, {type, {argument(L, 1)}});
}

int setScientists(lua_State* L) {
  return give(L, {OrderType::SetScientists, {option(L, 1, kScienceNames, kSciences), argument(L, 2)}});
}
int setTroopsAt(lua_State* L) {
  return give(L, {OrderType::SetTroops, {argument(L, 1), argument(L, 2), argument(L, 3), argument(L, 4)}});
}
int hireGeneral(lua_State* L) {
  return give(L, {OrderType::HireGeneral, {argument(L, 1), argument(L, 2), argument(L, 3), argument(L, 4)}});
}
int setGeneralDuty(lua_State* L) {
  const int target = lua_isnoneornil(L, 3) ? 0 : argument(L, 3);
  return give(L, {OrderType::SetGeneral, {argument(L, 1), option(L, 2, kDutyNames, 4), target}});
}

// --- Replacements for standard functions ---

int randomNumber(lua_State* L) {
  auto& rng = host(L).state.rng;
  if (lua_gettop(L) == 0) {
    lua_pushnumber(L, static_cast<double>(rng.real()));
    return 1;
  }
  const int low = lua_gettop(L) > 1 ? argument(L, 1) : 1, high = argument(L, lua_gettop(L) > 1 ? 2 : 1);
  const long long span = static_cast<long long>(high) - low + 1;
  luaL_argcheck(L, span >= 1 && span <= 2147483647, 1, "interval is empty or too large");
  lua_pushinteger(L, low + static_cast<lua_Integer>(rng.below(static_cast<int>(span))));
  return 1;
}

// The original would loop for as long as asked when repeating an empty string.
int repeatString(lua_State* L) {
  std::size_t length = 0;
  const char* text = luaL_checklstring(L, 1, &length);
  const lua_Integer n = luaL_checkinteger(L, 2);
  luaL_argcheck(L, length == 0 || n <= 1'000'000 / static_cast<lua_Integer>(length), 2, "resulting string too long");
  luaL_Buffer out;
  luaL_buffinit(L, &out);
  for (lua_Integer i = 0; length != 0 && i < n; ++i) luaL_addlstring(&out, text, length);
  luaL_pushresult(&out);
  return 1;
}

// Sorting badly ordered large tables could take minutes.
int sortTable(lua_State* L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  luaL_argcheck(L, lua_rawlen(L, 1) <= 10'000, 1, "too many elements to sort");
  const int arguments = lua_gettop(L);
  lua_pushvalue(L, lua_upvalueindex(1));
  lua_insert(L, 1);
  lua_call(L, arguments, 0);
  return 0;
}

int print(lua_State* L) {
  luaL_Buffer line;
  const int n = lua_gettop(L);
  luaL_buffinit(L, &line);
  for (int i = 1; i <= n; ++i) {
    if (i > 1) luaL_addchar(&line, '\t');
    luaL_tolstring(L, i, nullptr);
    luaL_addvalue(&line);
  }
  luaL_pushresult(&line);
  std::size_t length = 0;
  const char* text = lua_tolstring(L, -1, &length);
  auto& h = host(L);
  if (h.log.size() < kLogLines) h.log.emplace_back(text, std::min(length, kLogLineLength));
  return 0;
}

// Loads a named script and leaves its result, or an error message, on the stack.
int runNamedScript(lua_State* L, const char* name, int results) {
  const std::string* source = host(L).library.find(name);
  if (source == nullptr) {
    lua_pushfstring(L, "there is no script named '%s'", name);
    return LUA_ERRRUN;
  }
  // Text only: precompiled code could crash the interpreter.
  const int status = luaL_loadbufferx(L, source->data(), source->size(), (std::string("=") + name).c_str(), "t");
  return status != LUA_OK ? status : lua_pcall(L, 0, results, 0);
}

// Loads another script of the library, once per turn.
int require(lua_State* L) {
  const char* name = luaL_checkstring(L, 1);
  lua_getfield(L, LUA_REGISTRYINDEX, "general.modules");
  if (lua_getfield(L, -1, name) != LUA_TNIL) return 1;
  lua_pop(L, 1);
  lua_pushboolean(L, 1);
  lua_setfield(L, -2, name);  // breaks circular use
  if (runNamedScript(L, name, 1) != LUA_OK) return lua_error(L);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_pushboolean(L, 1);
  }
  lua_pushvalue(L, -1);
  lua_setfield(L, -3, name);
  return 1;
}

// Copies the listed functions of a standard library into a new global table.
void openSelected(lua_State* L, const char* name, lua_CFunction open, std::initializer_list<const char*> allowed) {
  luaL_requiref(L, name, open, 0);
  lua_newtable(L);
  for (const char* f : allowed) {
    lua_getfield(L, -2, f);
    lua_setfield(L, -2, f);
  }
  lua_setglobal(L, name);
  lua_pop(L, 1);
}

void openSandbox(lua_State* L) {
  // Left out on purpose: io, os, debug, package, coroutine; load and dofile; metatables and
  // pcall, which could defeat the limits; pattern matching and table.move, which can run
  // for very long without executing Lua instructions.
  luaL_requiref(L, "_G", luaopen_base, 1);
  lua_pop(L, 1);
  for (const char* f : {"collectgarbage", "dofile", "getmetatable", "load", "loadfile", "pcall", "rawequal", "rawget",
                        "rawlen", "rawset", "setmetatable", "warn", "xpcall"}) {
    lua_pushnil(L);
    lua_setglobal(L, f);
  }
  openSelected(L, "math", luaopen_math,
               {"abs", "ceil", "exp", "floor", "fmod", "huge", "log", "max", "maxinteger", "min", "mininteger", "modf",
                "pi", "sqrt", "tointeger", "type"});
  openSelected(L, "table", luaopen_table, {"concat", "insert", "remove", "sort", "unpack"});
  openSelected(L, "string", luaopen_string, {"byte", "char", "format", "len", "lower", "reverse", "sub", "upper"});
  lua_getglobal(L, "string");
  lua_pushcfunction(L, repeatString);
  lua_setfield(L, -2, "rep");
  lua_getglobal(L, "table");
  lua_getfield(L, -1, "sort");
  lua_pushcclosure(L, sortTable, 1);
  lua_setfield(L, -2, "sort");
  lua_pop(L, 2);
  // Methods of strings use the same selection.
  lua_pushliteral(L, "");
  if (lua_getmetatable(L, -1) != 0) {
    lua_getglobal(L, "string");
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
  }
  lua_pop(L, 1);
  lua_getglobal(L, "math");
  lua_pushcfunction(L, randomNumber);
  lua_setfield(L, -2, "random");
  lua_pop(L, 1);
  lua_register(L, "print", print);
  lua_register(L, "require", require);
  lua_newtable(L);
  lua_setfield(L, LUA_REGISTRYINDEX, "general.modules");
}

void openGame(lua_State* L, Host& h) {
  static const luaL_Reg functions[] = {
      {"own", ownCountry},
      {"neighbours", neighbours},
      {"generals", generals},
      {"battles", battles},
      {"troops", troops},
      {"scientist_wages", scientistWagesOf},
      {"soldier_wages", soldierWagesOf},
      {"price", priceOfGeneral},
      {"sow", amountOrder<OrderType::Sow>},
      {"sell_grain", amountOrder<OrderType::SellGrain>},
      {"buy_grain", amountOrder<OrderType::BuyGrain>},
      {"recruit_scientists", amountOrder<OrderType::RecruitScientists>},
      {"recruit_soldiers", amountOrder<OrderType::RecruitSoldiers>},
      {"dismiss_scientists", amountOrder<OrderType::DismissScientists>},
      {"dismiss_soldiers", amountOrder<OrderType::DismissSoldiers>},
      {"set_scientists", setScientists},
      {"set_troops", setTroopsAt},
      {"hire_general", hireGeneral},
      {"dismiss_general", amountOrder<OrderType::DismissGeneral>},
      {"set_general", setGeneralDuty},
      {nullptr, nullptr}};
  luaL_newlib(L, functions);
  const auto& s = h.state;
  set(L, "year", s.year);
  set(L, "last_year", kLastYear);
  set(L, "map_width", s.map.width);
  set(L, "countries", s.countryCount);
  set(L, "alive", s.alive());
  set(L, "recruit_cost", kRecruitCost);
  set(L, "max_scientists", kMaxScientists);
  set(L, "max_soldiers", kMaxSoldiers);

  const auto l = hiringLimits(s.rules);
  lua_newtable(L);
  set(L, "min_age", l.minAge);
  set(L, "max_age", l.maxAge);
  set(L, "min_skill", l.minSkill);
  set(L, "max_skill", l.maxSkill);
  set(L, "min_grade", l.minGrade);
  set(L, "max_grade", l.maxGrade);
  set(L, "min_speed", l.minSpeed);
  set(L, "max_speed", l.maxSpeed);
  lua_setfield(L, -2, "hiring");

  lua_newtable(L);
  for (std::size_t i = 1; i <= kBattleOrders; ++i) {
    lua_newtable(L);
    set(L, "skill", kOrderRequirements[i].skill);
    set(L, "general_morale", kOrderRequirements[i].generalMorale);
    set(L, "soldiers_morale", kOrderRequirements[i].soldiersMorale);
    const auto table = [&](const char* name, auto effect) {  // [enemy's last order][troop type]
      lua_newtable(L);
      for (std::size_t j = 1; j <= kBattleOrders; ++j) {
        lua_newtable(L);
        for (std::size_t t = 0; t < kTroopTypes; ++t) set(L, kTroopNames[t], effect(kStrikeTable[i][j][t]));
        lua_rawseti(L, -2, static_cast<lua_Integer>(j));
      }
      lua_setfield(L, -2, name);
    };
    table("damage", [](const StrikeEffect& e) { return e.damage; });
    table("morale_gain", [](const StrikeEffect& e) { return e.ownMoraleGain; });
    table("morale_loss", [](const StrikeEffect& e) { return e.enemyMoraleLoss; });
    lua_rawseti(L, -2, static_cast<lua_Integer>(i));
  }
  lua_setfield(L, -2, "battle_orders");
  lua_setglobal(L, "game");

  lua_newtable(L);
  for (const auto& [key, value] : h.own().memory) {
    lua_pushlstring(L, key.data(), key.size());
    lua_pushnumber(L, value);
    lua_rawset(L, -3);
  }
  lua_setglobal(L, "memory");
}

int keepMemory(lua_State* L) {
  auto& memory = *static_cast<std::map<std::string, double>*>(lua_touserdata(L, 1));
  lua_getglobal(L, "memory");
  if (!lua_istable(L, -1)) return luaL_error(L, "'memory' must stay a table");
  lua_pushnil(L);
  while (lua_next(L, -2) != 0) {
    if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TNUMBER)
      return luaL_error(L, "'memory' may only hold numbers with names");
    std::size_t length = 0;
    const char* key = lua_tolstring(L, -2, &length);
    const double value = lua_tonumber(L, -1);
    if (length > kMemoryKeyLength || memory.size() >= kMemoryEntries || !std::isfinite(value))
      return luaL_error(L, "'memory' holds too much or a number that is not finite");
    memory[std::string(key, length)] = value;
    lua_pop(L, 1);
  }
  return 0;
}

// Runs inside lua_pcall, so that even a lack of memory during the setup is reported.
int playScript(lua_State* L) {
  auto& h = host(L);
  openSandbox(L);
  openGame(L, h);
  lua_sethook(L, countInstructions, LUA_MASKCOUNT, kHookInterval);
  if (runNamedScript(L, h.own().script.c_str(), 0) != LUA_OK) return lua_error(L);
  if (lua_getglobal(L, "play") != LUA_TFUNCTION) return luaL_error(L, "the script has no function 'play'");
  lua_call(L, 0, 0);
  return 0;
}

}  // namespace

ScriptLibrary::ScriptLibrary() : sources_(embeddedScripts()) {}

std::vector<std::string> ScriptLibrary::players() const {
  std::vector<std::string> result;
  for (const auto& [name, source] : sources_)
    if (offers(name)) result.push_back(name);
  return result;
}

bool ScriptLibrary::offers(const std::string& name) const { return name.find('/') == std::string::npos && find(name) != nullptr; }

const std::string* ScriptLibrary::find(const std::string& name) const {
  const auto found = sources_.find(name);
  return found == sources_.end() ? nullptr : &found->second;
}

void ScriptLibrary::addFolder(const std::string& path) {
  const auto options = std::filesystem::directory_options::skip_permission_denied;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(path, options)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".lua") continue;
    std::ifstream in(entry.path(), std::ios::binary);
    add(entry.path().lexically_relative(path).replace_extension().generic_string(), std::string(std::istreambuf_iterator<char>(in), {}));
  }
}

ScriptResult playTurn(GameState& state, int country, const ScriptLibrary& library, const ScriptLimits& limits) {
  ScriptResult result;
  result.country = country;
  GameState work = state;  // replaces the real one only if all goes well
  Host h{work, country, library, limits, 0, 0, {}};
  const std::unique_ptr<lua_State, void (*)(lua_State*)> lua(lua_newstate(allocate, &h), lua_close);
  if (!lua) {
    result.error = "not enough memory for the script";
    return result;
  }
  lua_State* L = lua.get();
  *static_cast<Host**>(lua_getextraspace(L)) = &h;

  std::map<std::string, double> memory;
  lua_pushcfunction(L, playScript);
  int status = lua_pcall(L, 0, 0, 0);
  if (status == LUA_OK) {
    lua_pushcfunction(L, keepMemory);
    lua_pushlightuserdata(L, &memory);
    status = lua_pcall(L, 1, 0, 0);
  }
  result.log = std::move(h.log);
  if (status != LUA_OK) {
    const char* message = lua_tostring(L, -1);
    result.error = message != nullptr ? message : "unknown error";
    return result;
  }
  work.country(country).memory = std::move(memory);
  state = std::move(work);
  return result;
}

std::vector<ScriptResult> playComputerTurns(GameState& state, const ScriptLibrary& library, const ScriptLimits& limits) {
  std::vector<ScriptResult> results;
  for (int c = 1; c <= state.countryCount; ++c) {
    const auto& country = state.country(c);
    if (country.alive && country.controller == Controller::Computer && country.population() > 0)
      results.push_back(playTurn(state, c, library, limits));
  }
  return results;
}

}  // namespace general
