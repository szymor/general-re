-- The decisions shared by both computer players of The General 4.5h.
-- They follow docs/mechanics.md, section 9, step by step and use random numbers in the
-- same order as the original, so that both can be compared (tests/ai_test.cpp).

local classic = {}

local ALL_SCIENCES = { "urban", "demographic", "agrarian", "financial", "military", "scientific" }

local me                 -- this country, as it was when last looked at
local around             -- its neighbours, as a list in the order of country numbers
local alive_share        -- countries still alive / countries at the start
local threatened, calm, dominant, overshadowed
local saved              -- money put aside for a general this year

local function look()
  me = game.own()
end

local function trunc(x)
  return math.tointeger(x >= 0 and math.floor(x) or math.ceil(x))
end

local function chance(p)
  return math.random() < p
end

-- Random whole number from 0 to n - 1. Draws a number even if there is no choice.
local function below(n)
  if n < 1 then
    math.random()
    return 0
  end
  return math.random(n) - 1
end

local function must(ok, reason)
  if not ok then
    error(reason, 2)
  end
end

local function science(name)
  return me.sciences[name]
end

local function harvest_value()
  return me.sown * science("agrarian").value * science("financial").value
end

-- 1. Situation ----------------------------------------------------------------------------

local function assess()
  local threat_level = ({ 1.3, 1.25, 1.2 })[me.personality]
  local calm_level = ({ 1.2, 1.18, 1.15 })[me.personality]
  local equal_share = game.map_width * game.map_width / game.alive
  threatened, calm = false, true
  for _, n in ipairs(around) do
    if n.strength > threat_level then threatened = true end
    if n.strength > calm_level then calm = false end
  end
  if game.year < 30 and me.area < equal_share then
    calm = false
    if me.times_attacked > 0 then threatened = true end
  end
  if alive_share < 0.2 then
    threatened, calm = true, false
  end

  dominant, overshadowed = true, false
  for _, n in ipairs(around) do
    if me.area < n.area / 1.1 then overshadowed = true end
    if me.area < 1.1 * n.area or me.area < equal_share then dominant = false end
  end
  return equal_share
end

-- 2. Too many scientists for a country in trouble -----------------------------------------

local function release_scientists(equal_share)
  if not (me.area < equal_share and threatened and overshadowed) then return end
  for _ = 1, 10 do
    local crop = me.sowable * science("agrarian").value * science("financial").value
    if game.scientist_wages(me.scientists) <= crop / 2 then return end
    for _, name in ipairs(ALL_SCIENCES) do
      must(game.set_scientists(name, 0))
    end
    must(game.dismiss_scientists(trunc(me.scientists / 10)))
    look()
  end
end

-- 4. Generals -----------------------------------------------------------------------------

local function hire(best)
  if best then
    must(game.hire_general(best.age, best.skill, best.grade, best.speed))
    look()
  end
end

-- Buys the best general it can afford at once, starting from a poor one.
local function hire_in_emergency()
  local limits = game.hiring
  local age, skill, grade, speed = 30, 1, 3, 0
  local best
  while true do
    local improved = false
    if skill < limits.max_skill then
      skill, improved = math.min(skill + 5, limits.max_skill), true
    elseif grade < 5 then
      grade, improved = grade + 1, true
    end
    if age > 15 then
      age, improved = math.max(age - 2, limits.min_age), true
    end
    if speed < 96 then
      speed, improved = speed + 1, true
    end
    if not improved or game.price(age, skill, grade, speed) > me.money then break end
    best = { age = age, skill = skill, grade = grade, speed = speed }
  end
  hire(best)
end

local function choose_general(wanted)
  local generals = #game.generals()
  local grade = 3
  below(1)  -- the original draws a number here and ignores it
  if chance(0.05) and generals < 4 then grade = 5 end
  local r = below(10)
  for _, w in ipairs(wanted) do
    local speed = w.speed + (w.spread and r or 0)
    local skill = w.skill or 1
    if game.price(w.age, skill, w.grade, speed) <= me.money
      and generals >= (w.at_least or 0) and generals <= (w.at_most or 10)
      and chance(w.chance)
    then
      return { age = w.age, skill = skill, grade = w.grade, speed = speed }, true
    end
  end
  return { age = 30, skill = 1, grade = grade, speed = game.hiring.min_speed }, false
end

local function improve(g)
  local limits = game.hiring
  if (alive_share < 0.3 and g.speed > 50 or g.speed == 100) and g.skill < 30 then
    g.skill = math.min(g.skill + 5, limits.max_skill)
  end
  if g.grade == 2 then
    if chance(0.2) then g.grade = 3 end
  elseif g.grade == 3 then
    if chance(0.3) then g.grade = 4 end
  elseif g.grade == 4 then
    if chance(0.05) then g.grade = 5 end
  end
  if g.age > 15 then
    g.age = math.max(15, g.age - (alive_share <= 0.2 and 2 or 5))
  end
  if g.speed == 0 then
    g.speed = 1
  elseif chance(0.9) then
    g.speed = math.min(100, g.speed + below(game.year // 10) + 1 + game.year // 20)
  end
end

-- Chooses a general from the list and makes him better for as long as he is affordable.
local function hire_wanted(wanted)
  local g, found = choose_general(wanted)
  local best
  if not found then improve(g) end
  while game.price(g.age, g.skill, g.grade, g.speed) <= me.money do
    best = { age = g.age, skill = g.skill, grade = g.grade, speed = g.speed }
    if g.skill >= 30 and g.grade == 5 and g.age == 15 and g.speed == 100 then break end
    improve(g)
  end
  hire(best)
end

local function save_money()
  saved = me.money
  memory.saving = 1
end

local function consider_generals(wanted, harvest)
  local generals = #game.generals()
  if generals < 3 then
    local dangerous = 0
    for _, n in ipairs(around) do
      if n.attitude < 50 or n.strength > 1.2 then dangerous = dangerous + 1 end
    end
    if generals < dangerous then
      hire_in_emergency()
      generals = #game.generals()
    end
  end

  local year = game.year
  local room = generals < #around + 2 and generals < 10
  local saving = (memory.saving or 0) ~= 0

  -- Start saving?
  if year > 1 and year < 85 and room and not threatened and not saving then
    local wages = game.scientist_wages(me.scientists) + game.soldier_wages(me.soldiers)
    if (chance(0.1) or wages < harvest / 1.5)
      and (year > 20 or generals <= me.personality and chance(0.5))
      and game.scientist_wages(me.scientists) > harvest / 4
    then
      return save_money()
    end
  end
  -- Go on saving?
  if not threatened and not overshadowed and saving then
    if chance(0.5) and game.price(20, 1, 4, trunc(year / 2 + 5)) > me.money then
      return save_money()
    end
    if chance(0.5) and me.area > me.peasants and year > 20 then
      return save_money()
    end
  end

  local money = me.money
  if game.price(30, 1, 4, 1) < money
    and (year > 20 or generals < me.personality and chance(0.5) or saving)
    and (generals < 4 or year > 20)
    and (generals < 4 or money > harvest
      or year <= 40 and game.price(40, 1, 2, 100) < money
      or year >= 40 and year <= 60 and game.price(30, 1, 2, 100) < money
      or game.price(25, 1, 3, 60) < money
      or chance(0.01))
    and not threatened and room
  then
    hire_wanted(wanted)
  end
  memory.saving = 0
end

-- 5. Recruiting ---------------------------------------------------------------------------

-- Recruits one by one until the given shares of the population are reached or a limit applies.
local function recruit(scientist_share, soldier_share)
  local needed = 0
  for _, name in ipairs(ALL_SCIENCES) do
    needed = needed + me.sciences[name].needed
  end
  if needed < me.scientists * science("scientific").value then scientist_share = 0 end

  local cost = game.recruit_cost
  local money = me.money - saved
  local peasants, scientists, soldiers = me.peasants, me.scientists, me.soldiers
  local population = me.population
  local crop = harvest_value()
  local scientist_wages, soldier_wages = game.scientist_wages(scientists), game.soldier_wages(soldiers)

  local function add_scientist()
    if peasants <= 0 or cost >= money then return false end
    peasants, scientists, money = peasants - 1, scientists + 1, money - cost
    return true
  end

  repeat
    local recruited = false
    local allowed = game.year < 20 or scientist_wages < crop / 1.5 or soldiers > me.area / 5
    if allowed and threatened and scientist_wages >= crop / 4 then allowed = false end
    if allowed and dominant and me.personality ~= 1 and soldiers <= me.area / 10 then allowed = false end
    if allowed and scientists / population < scientist_share and add_scientist() then
      recruited = true
      add_scientist()
      add_scientist()
    end
    if peasants > 0 and soldiers / population < soldier_share and cost < money then
      peasants, soldiers, money = peasants - 1, soldiers + 1, money - cost
      recruited = true
    end
    scientist_wages, soldier_wages = game.scientist_wages(scientists), game.soldier_wages(soldiers)
    local wages = scientist_wages + soldier_wages
    local income = threatened and money + crop / 1.01 or money / 3 + crop / 1.1
  until not recruited or income < wages or peasants * 1.5 < me.area
    or scientists + 3 > game.max_scientists or soldiers >= game.max_soldiers

  must(game.recruit_scientists(scientists - me.scientists))
  must(game.recruit_soldiers(soldiers - me.soldiers))
  look()
end

-- 6. Science ------------------------------------------------------------------------------

-- Limits for one random number from 0 to 99: urban, demographic, agrarian, financial,
-- military, scientific.
local function assign_scientists(weights)
  local assigned = {}
  for _, name in ipairs(ALL_SCIENCES) do
    must(game.set_scientists(name, 0))
    assigned[name] = 0
  end
  look()
  local idle = me.scientists
  local s = me.sciences
  local work = s.scientific.value
  local top = s.scientific.level
  local density = me.population / (me.area * s.urban.value)

  -- Just enough scientists to make the discovery this year.
  local function finish(name)
    if assigned[name] ~= 0 or idle <= 0 then return end
    local n = math.min(idle, trunc((s[name].needed - s[name].progress) / work) + 1)
    assigned[name] = n
    idle = idle - n
  end

  for _, name in ipairs(ALL_SCIENCES) do
    if s[name].progress > work then finish(name) end
  end

  local lowest = "demographic"
  for i = 2, 6 do
    if s[ALL_SCIENCES[i]].level < s[lowest].level then lowest = ALL_SCIENCES[i] end
  end
  if game.year > 20 and (chance(0.2) or alive_share < 0.7 and chance(0.5)) then finish(lowest) end

  local roomy = me.population < me.area * 2
  if threatened or alive_share < 0.5 and chance(0.5) or not calm and chance(0.2) then
    if s.military.level < top - 2 then finish("military") end
    if s.demographic.level < top - 2 and roomy then finish("demographic") end
  end
  if s.military.level < top - 5 then finish("military") end
  if s.demographic.level < top - 5 and roomy then finish("demographic") end
  if s.agrarian.level < top - 5 then finish("agrarian") end
  if s.financial.level < top - 5 then finish("financial") end
  for i = 1, 4 do
    if s[ALL_SCIENCES[i]].level >= top then finish("scientific") end
  end

  -- Differences between the personalities
  local p = ({
    { lead = alive_share <= 0.7 and 5 or 6, crowded = 0.95, people = 2, room = 0.85, behind = 3, from = 25, agrarian = 0.8, military = 6 },
    { lead = alive_share <= 0.7 and 4 or 5, crowded = 0.9, people = 2, room = 0.9, behind = 2, from = 20, agrarian = 0.95, military = 5 },
    { lead = 4, crowded = 0.9, people = 2.5, room = 0.95, behind = 2, from = 15, agrarian = 0.8, military = 4 },
  })[me.personality]

  local function not_too_far_ahead()
    return top < s.agrarian.level + p.lead and top < s.financial.level + p.lead
  end
  if me.personality == 1 then
    if not_too_far_ahead()
      and (chance(0.9) and alive_share > 0.8 or chance(0.7) and alive_share < 0.9 or calm and chance(0.6))
    then
      finish("scientific")
    end
  elseif (chance(0.7) and alive_share > 0.8 or chance(0.6) and alive_share < 0.8) and not_too_far_ahead() then
    finish("scientific")
  end

  local year = game.year
  if density > p.crowded
    and (year < 25 and chance(0.6) and s.urban.level < 6
      or year >= 25 and year < 61 and chance(0.2) and s.urban.level < 8)
  then
    finish("urban")
  end
  if me.population < me.area * p.people and density < p.room
    and s.demographic.level + p.behind < top and year > p.from
  then
    finish("demographic")
  end
  if s.agrarian.level < top or s.financial.level < top then
    if s.financial.level < s.agrarian.level then
      finish("financial")
    elseif chance(p.agrarian) then
      finish("agrarian")
    end
  else
    finish("scientific")
  end
  if s.military.level < top - p.military then finish("military") end

  if threatened then weights = { 5, 15, 35, 55, 90, 100 } end
  for _ = 1, 1001 do
    if idle <= 0 then break end
    local r = below(100)
    for i = 1, 6 do
      if r < weights[i] then
        finish(ALL_SCIENCES[i])
        break
      end
    end
  end
  for _, name in ipairs({ "military", "demographic", "agrarian", "financial", "scientific", "urban" }) do
    finish(name)
  end

  for _, name in ipairs(ALL_SCIENCES) do
    must(game.set_scientists(name, assigned[name]))
  end
end

-- The original recruits one more person when a share is reached exactly.
local function inclusive(share)
  return share + 1e-12
end

-- By personality: last year of a period, shares of scientists and soldiers, weights of sciences.
-- "few" soldiers: none while calm, otherwise a fifth.
local few = "few"
local plans = {
  {
    { 25, 0.3, few, { 20, 40, 60, 80, 1, 100 } },
    { 34, inclusive(0.4), few, { 10, 20, 70, 80, 1, 100 } },
    { 49, inclusive(0.4), 0.3, { 10, 20, 50, 70, 80, 100 } },
    { 65, inclusive(0.4), 0.3, { 5, 15, 40, 65, 90, 100 } },
    { 120, inclusive(0.4), inclusive(0.4), { 5, 15, 40, 65, 90, 100 } },
  },
  {
    { 10, 0.25, few, { 20, 40, 60, 80, 1, 100 } },
    { 20, 0.3, few, { 20, 40, 60, 80, 1, 100 } },
    { 31, 0.35, few, { 10, 30, 60, 80, 1, 100 } },
    { 42, inclusive(0.4), 0.3, { 10, 25, 55, 85, 95, 100 } },
    { 62, inclusive(0.4), 0.3, { 10, 20, 40, 60, 90, 100 } },
    { 120, 0.3, inclusive(0.4), { 10, 20, 40, 60, 90, 100 } },
  },
  {
    { 15, 0.25, 0, { 10, 30, 55, 80, 1, 100 } },
    { 24, 0.3, inclusive(0.2), { 10, 20, 45, 70, 80, 100 } },
    { 35, 0.35, 0.3, { 10, 20, 45, 70, 80, 100 } },
    { 49, inclusive(0.4), 0.3, { 5, 20, 40, 60, 90, 100 } },
    { 70, inclusive(0.4), inclusive(0.4), { 5, 20, 40, 60, 90, 100 } },
    { 120, 0.3, 0.5, { 5, 20, 40, 60, 90, 100 } },
  },
}

local function recruit_and_research(harvest)
  if threatened and not dominant then
    local wages = game.scientist_wages(me.scientists) + game.soldier_wages(me.soldiers)
    local all_out = alive_share < 0.1 or chance(0.1) or harvest - wages < me.money / 2
    recruit(inclusive(0.001), all_out and 0.5 or inclusive(0.01))
    assign_scientists({ 5, 20, 40, 60, 90, 100 })
    return
  end
  for _, period in ipairs(plans[me.personality]) do
    if game.year <= period[1] then
      local soldiers = period[3]
      if soldiers == few then
        local patience = me.personality == 1 and 2 or 1
        soldiers = calm and me.times_attacked <= patience and 0 or inclusive(0.2)
      end
      recruit(period[2], soldiers)
      assign_scientists(period[4])
      return
    end
  end
end

-- 7. Targets ------------------------------------------------------------------------------

local function main_threat()
  local best, threat = 0, nil
  for _, n in ipairs(around) do
    local danger = (n.destroyed + 1) * (n.strength / (n.attitude / 100 + 1) / (n.borders / 20 + 1))
    if danger > best then best, threat = danger, n end
  end
  return threat
end

local function find_victim()
  local victim
  if game.year < 35 and chance(0.3) then
    local least = me.times_attacked
    for _, n in ipairs(around) do
      if n.times_attacked <= least and chance(0.7) then least, victim = n.times_attacked, n end
    end
    if victim then return victim end
  end

  if alive_share > 0.2 then
    local least = 100
    for _, n in ipairs(around) do
      local liking = n.attitude - n.anger * n.anger
      if n.attitude < me.personality * 10 and liking <= least then least, victim = liking, n end
    end
    if victim then return victim end
  end

  local function resistance(n)
    return (n.attitude / 200 + 1) * (n.area * (n.borders / 30 + 1) / (n.anger + 2))
  end
  local least = 200000
  for _, n in ipairs(around) do
    if n.area < me.area / 2 and resistance(n) <= least then least, victim = resistance(n), n end
  end
  if victim then return victim end

  local most = 0
  for _, n in ipairs(around) do
    if n.population / n.area < 1.4 then
      local emptiness = (n.anger + 2) * (n.area / n.population / (n.attitude / 200 + 1))
      if emptiness > most then most, victim = emptiness, n end
    end
  end
  if victim then return victim end

  for _, n in ipairs(around) do
    if resistance(n) <= least then least, victim = resistance(n), n end
  end
  return victim
end

-- 8. Soldiers -----------------------------------------------------------------------------

local function army(target)
  local a, b, c = game.troops(target)
  return a + b + c
end

local function unassigned()
  return game.own().unassigned_soldiers
end

-- Adds n soldiers to an army, or takes them away if n is negative, and divides it evenly.
local function reinforce(target, n)
  local size = math.max(0, math.min(army(target) + n, army(target) + unassigned()))
  must(game.set_troops(target, (size + 2) // 3, (size + 1) // 3, size // 3))
end

local function deploy(harvest, wages, threat, victim)
  local home = me.id
  local p = me.personality
  must(game.set_troops(home, 0, 0, 0))
  for _, n in ipairs(around) do
    must(game.set_troops(n.id, 0, 0, 0))
  end
  local all = me.soldiers
  local soldier_wages = game.soldier_wages(all)

  if threatened and not dominant then
    if harvest / wages >= 1.3 and p ~= 3 then reinforce(victim, all * 9 // 10) end
    reinforce(threat, unassigned())
  elseif threatened then
    if soldier_wages > harvest / 2 and p ~= 3 and chance(0.6) then reinforce(threat, all // 2) end
    reinforce(victim, unassigned())
  elseif overshadowed then
    reinforce(soldier_wages > harvest / (p + 2) and threat or home, all)
  elseif not dominant then
    local crowded = me.population / me.area > 1.5
    local strong = soldier_wages > harvest / (p * 2) or all > me.area / 10
    reinforce((crowded or p == 3) and strong and victim or home, all)
  else
    if soldier_wages >= harvest / 1.5 or all >= me.area / 2 or not chance(0.8) then
      if p == 1 then
        reinforce(victim, all * 7 // 10)
      else
        reinforce(threat, all * 9 // 10)
      end
    end
    reinforce(home, unassigned())
  end
end

-- 9. Commanders ---------------------------------------------------------------------------

local function usable_orders(g)
  local n = 0
  for _, order in ipairs(game.battle_orders) do
    if g.skill >= order.skill then
      if g.morale >= order.general_morale then n = n + 1 end
      if g.morale >= order.soldiers_morale then n = n + 1 end
    end
  end
  return n
end

local function attacker_value(g)
  return usable_orders(g) + g.speed / 20 + g.age / 30 + g.morale / 10
end
local function fast_value(g)
  return usable_orders(g) + g.speed / 5 + g.age / 40 + g.morale / 10
end
local function expendable_value(g)
  return g.age / 5 - g.speed / 5 - usable_orders(g)
end

-- Gives the free general with the highest value a post.
local function appoint(value, worst, duty, target)
  local best, chosen = worst, nil
  for _, g in ipairs(game.generals()) do
    if g.target == 0 and value(g) > best then best, chosen = value(g), g end
  end
  if chosen then must(game.set_general(chosen.id, duty, target)) end
  return chosen ~= nil
end

local function command(harvest, threat, victim, victim_area)
  local home = me.id
  local p = me.personality
  for _, g in ipairs(game.generals()) do
    must(game.set_general(g.id, "rest"))
  end

  local threat_met = false
  if army(threat) > 0 then
    if game.soldier_wages(army(threat)) >= harvest / 6 then
      threat_met = appoint(attacker_value, 0, "attack", threat)
    elseif threatened then
      threat_met = appoint(expendable_value, -100, "attack", threat)
    else
      reinforce(threat, -army(threat))
      reinforce(army(victim) == 0 and home or victim, unassigned())
    end
  end

  if victim ~= threat or not threat_met then
    if army(victim) > victim_area / 20 + 1 then
      appoint(fast_value, 0, "attack", victim)
    else
      reinforce(victim, -army(victim))
      reinforce(home, unassigned())
    end
  end

  local guard = army(home)
  if game.soldier_wages(guard) > harvest / (p + 3)
    or guard > me.population * science("demographic").value / 100
    or #game.generals() > 5 and guard > 0
  then
    appoint(fast_value, 0, "defend", home)
  end
end

local function train()
  local free = game.generals()
  local count = #free
  for _, g in ipairs(free) do
    if g.target == 0 then
      if g.age >= 55 and g.skill + g.speed + g.morale <= 200 and count >= #around + 2 and game.year <= 90 then
        must(game.dismiss_general(g.id))
        count = count - 1
      elseif g.skill < 30 then
        must(game.set_general(g.id, "study"))
      elseif below(17) + 80 > g.morale or g.skill >= 100 then
        must(game.set_general(g.id, "rest"))
      else
        must(game.set_general(g.id, "study"))
      end
    end
  end
end

-- Plays a year. `wanted` lists the generals to look for.
function classic.play(wanted)
  look()
  around = game.neighbours()
  alive_share = game.alive / game.countries
  saved = 0
  if #around == 0 then return end

  release_scientists(assess())

  must(game.sow(me.sowable))
  must(game.sell_grain(game.own().grain))
  look()

  local harvest = trunc(harvest_value())
  consider_generals(wanted, harvest)
  recruit_and_research(harvest)

  look()
  local wages = game.scientist_wages(me.scientists) + game.soldier_wages(me.soldiers) + 1
  local threat, victim = main_threat(), find_victim()
  deploy(harvest, wages, threat.id, victim.id)
  command(harvest, threat.id, victim.id, victim.area)
  train()
end

return classic
