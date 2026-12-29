-- Computer player "strategist". It is not from the original game.
--
-- Every year it calculates battles, harvests and research with the rules of the game and
-- chooses what should pay off most. It knows only what a human in its place would see:
-- armies of others only from battles against them, which it notes in "memory", and it guesses
-- the rest. It draws no random numbers and divides soldiers evenly among the three weapons.
--
-- The numbers below come from thousands of games against the other computer players and
-- against versions of itself.
local P = {
  -- Economy
  horizon = 20,  -- years ahead for which science should pay
  science_hurdle = 0.66,  -- a scientist must bring this many times his wage
  urban = 2.72,  -- weights of the sciences
  demographic = 1.89,
  agrarian = 1.45,
  financial = 1.54,
  military_early = 1.77,
  military_late = 2.9,
  scientific = 2.66,
  demographic_least = 0.1,  -- demographic science in a full country
  crowd = 0.265,  -- value of a peasant without land of his own
  budget = 0.934,  -- share of the next harvest that may be planned with
  science_share = 0.804,  -- largest share of the harvest for scientists' wages
  labour = 0.663,  -- peasants per cell who are never recruited
  recruiting = 0.246,  -- share of the recruiting price counted in one year
  -- War
  land_years = 6.98,  -- years of harvest that conquered land is worth
  empty = 0.171,  -- value of land we have no people for
  last_blow = -151,  -- for destroying a country, in years of a cell's harvest
  war_year = 28,  -- no attacks before, unless attacked
  guards_early = 0.0923,  -- guess: defenders per inhabitant of an unknown country
  guards_late = 0.233,
  chance_none = 0.681,  -- chance that a country is not defended
  chance_many = 0.263,  -- chance that it has many more defenders
  many = 2.12,  -- how many times more
  life = 2.33,  -- value of a soldier, in recruiting prices
  new_enemy = 3.36,  -- price of attacking a friendly country
  grudge = 1.11,  -- those who dislike us are better victims
  war_budget = 0.88,  -- largest share of the budget for soldiers
  march_again = 0.394,  -- share of an army seen last year that we may meet at the border
  shield = 0.851,  -- value of beating an army before it reaches us
  foe_skill = 52,  -- assumed skill of generals met at the border
  foe_military = 1,  -- assumed military science of others, compared with ours
  -- Generals
  first_general = 1.5,  -- year of the first general
  generals_early = 2.5,  -- how many generals to have
  generals_late = 6.9,
  heir_age = 58,  -- generals older than this no longer count
  general_price = 1.1,  -- most to pay for one, in harvests
  grade = 0.504,  -- what makes a good general
  speed = 1.03,
  price = 1.06,
  age = 1.57,
  rest = 73,  -- morale below which a general rests
  least_skill = 8.44,  -- skill needed to command
  -- Defence
  raid_early = 0.0991,  -- chance that a neighbour attacks this year
  raid_late = 0.069,
  raid_again = 0.147,  -- the same if he attacked lately
  raid_size_early = 0.0804,  -- soldiers he would send per inhabitant
  raid_size_late = 0.0522,
  raid_year = 19.7,  -- first year in which to expect attacks
  raid_skill = 23.3,  -- assumed skill and speed of his general
  raid_speed = 41.7,
  land_lost = 0.424,  -- value of our land, compared with conquered land
  keeper_speed = 1.01,  -- value of speed in the general who stays at home
  -- Under siege: an early attacker who comes back every year
  siege_from = 2.3,  -- about so many attacks in a row are a siege
  siege_until = 35,  -- later, attacks are normal
  siege_again = 0.95,  -- chance that he comes again
  siege_growth = 1.5,  -- his next army, compared with the last
  siege_skill = 60,  -- assumed skill of his general
  siege_land = 4,  -- value of our land
  siege_science = 0.335,  -- largest share of the harvest for scientists
  revenge = 4,  -- how much more his land is worth
}

local SCIENCES = { "urban", "demographic", "agrarian", "financial", "military", "scientific" }
local STEP = { urban = 0.07, demographic = 0.2, agrarian = 0.05, financial = 0.5, military = 10, scientific = 0.1 }

local worst  -- how sure we are of being under siege, 0 to 1
local under_attack  -- somebody attacked last year
local me, around, generals, cell_income, harvest, years_left, year

local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function whole(x) return math.tointeger(math.floor(clamp(x, -1e9, 1e9))) end

-- Battles ---------------------------------------------------------------------------------
local orders
local function prepare_orders()
  orders = {}
  for i, o in ipairs(game.battle_orders) do
    local d, g, l = {}, {}, {}
    for j = 1, 8 do
      d[j] = (o.damage[j].knights + o.damage[j].archers + o.damage[j].cavalry) / 3
      g[j] = (o.morale_gain[j].knights + o.morale_gain[j].archers + o.morale_gain[j].cavalry) / 3
      l[j] = (o.morale_loss[j].knights + o.morale_loss[j].archers + o.morale_loss[j].cavalry) / 3
    end
    orders[i] = { skill = o.skill, gm = o.general_morale, sm = o.soldiers_morale, d = d, g = g, l = l }
  end
end

-- The orders a general may give, for best_order().
local function known_orders(skill, morale)
  local list = {}
  for i = 1, 8 do
    if skill >= orders[i].skill and morale >= orders[i].gm then list[#list + 1] = i end
  end
  return list
end

local function best_order(known, sm, last, few)
  local b, bv = 1, 0
  for k = 1, #known do
    local i = known[k]
    local o = orders[i]
    if sm >= o.sm then
      local v = o.d[last]
      if few and (i == 6 or i == 7) then v = v * 1000 end
      if v >= bv then b, bv = i, v end
    end
  end
  return b
end

-- Returns how many attackers and defenders are left.
local function battle(a, aknown, amorale, am, d, dknown, dmorale, dm, prepared)
  local as, ds, last = amorale, dmorale, 1
  if d <= 0 then return a, 0 end
  for _ = 1, 20 do
    local o = best_order(aknown, as, last, a < d / 1.5)
    local t = orders[o]
    local k = math.max(1, math.floor(a * t.d[last] * am / 100 / (prepared and 2 or 1) / dm + 0.5))
    if k >= d then return a, 0 end
    d = d - k
    as = math.min(100, as + t.g[last]); ds = math.max(0, ds - a * t.l[last] / d)
    local r = best_order(dknown, ds, o, d < a / 1.5)
    t = orders[r]
    k = math.max(1, math.floor(d * t.d[o] * dm / 100 / am + 0.5))
    if k >= a then return 0, d end
    a = a - k
    ds = math.min(100, ds + t.g[o]); as = math.max(0, as - d * t.l[o] / a)
    last = r
  end
  return a, d
end

local function captured(speed, n)
  return (0.7 + speed / 166) * 0.9995 * (1 - 0.9995 ^ n) / 0.0005
end

-- Science ---------------------------------------------------------------------------------
local function science_list(war_spending)
  local s = me.sciences
  local limit = me.area * s.urban.value
  local full = me.population / limit
  local worker = me.population < me.area * 1.5 and cell_income or cell_income * P.crowd
  local T = math.min(P.horizon, years_left)
  local list = {}
  for _, name in ipairs(SCIENCES) do
    local x = s[name]
    local up = STEP[name] * (1 + (x.level + 1) / 5)
    local v
    if name == "agrarian" then v = me.sown * s.financial.value * up * T * P.agrarian
    elseif name == "financial" then v = me.sown * s.agrarian.value * up * T * P.financial
    elseif name == "urban" then
      v = me.area * up * worker * T * 0.5 * clamp((full - 0.8) * 5, 0, 1) * P.urban
    elseif name == "demographic" then
      v = me.population * up / 100 * worker * T * T / 2
        * clamp((1 - full) * 5, P.demographic_least, 1) * P.demographic
    elseif name == "military" then
      v = up / x.value * war_spending * T
        * (P.military_early + (P.military_late - P.military_early) * clamp((year - 15) / 40, 0, 1))
    else v = up / x.value * game.scientist_wages(math.min(me.scientists + 50, game.max_scientists)) * T * P.scientific end
    list[#list + 1] = { name = name, need = math.max(1, x.needed - x.progress), rate = v / math.max(1, x.needed - x.progress * 0.5) }
  end
  table.sort(list, function(a, b) return a.rate > b.rate end)
  return list
end

local function wanted_scientists(list, most_wages)
  local work = me.sciences.scientific.value
  local n, filled, i = 0, 0, 1
  while i <= #list and n < game.max_scientists do
    local wage = 1.6 * (n + 1) ^ 0.6 + (n >= me.scientists and 100 * P.recruiting or 0)
    if me.peasants - (n - me.scientists) < me.area * P.labour then wage = wage + 1e9 end
    if list[i].rate * work < wage * P.science_hurdle or (n + 1) ^ 1.6 > most_wages then break end
    n = n + 1
    filled = filled + work
    if filled >= list[i].need then filled, i = 0, i + 1 end
  end
  return n
end

-- Generals --------------------------------------------------------------------------------
local GRADE = { 1, 3, 9, 18, 36 }
local function hire()
  local count = 0
  for _, g in ipairs(generals) do if g.age < P.heir_age then count = count + 1 end end
  local want = year < P.first_general and 0 or P.generals_early + (P.generals_late - P.generals_early) * math.min(1, year / 60)
  if under_attack then want = math.max(want, 2) end
  if count >= want - 0.5 or #generals >= me.max_generals then return end
  local land = game.map_width * game.map_width / game.countries
  local most = harvest * P.general_price
  local best, bu
  for _, speed in ipairs({ 3, 7, 12, 20, 30, 45, 60, 80, 100 }) do
    local pace = math.floor((0.3 * speed) ^ 1.15) + 1
    for grade = 2, 5 do
      for _, age in ipairs({ 15, 20, 30, 40 }) do
        for _, skill in ipairs({ 1, 30 }) do
          local price = land * (skill + 1) / 4 * GRADE[grade] / (age / 15) * pace
          if price <= most then
            local ready = math.max(0, 30 - skill) / grade
            local u = P.grade * grade * 0.5 - ready * 0.05 + P.speed * (speed / 100) + skill / 40 - P.age * (age - 15) / 20
              - P.price * math.log(price / (most / P.general_price) + 0.05)
            if not bu or u > bu then best, bu = { age, skill, grade, speed }, u end
          end
        end
      end
    end
  end
  if not best then return 0 end
  local price = game.price(best[1], best[2], best[3], best[4])
  if price <= me.money then
    game.hire_general(best[1], best[2], best[3], best[4])
    me = game.own(); generals = game.generals()
    return 0
  end
  return price
end

-- War -------------------------------------------------------------------------------------
local function remember()
  local seen = {}
  under_attack = false
  for _, n in ipairs(around) do
    local a = memory["a" .. n.id]
    if a then memory["a" .. n.id] = a > 5 and a * 0.6 or nil end
    local c = memory["c" .. n.id]
    if c then memory["c" .. n.id] = c > 0.5 and c - 0.5 or nil end
  end
  for _, b in ipairs(game.battles()) do
    if b.result then
      if b.attacker == me.id then
        if b.border == 0 then memory["h" .. b.defender] = b.defenders end
      else
        if not seen[b.attacker] then
          seen[b.attacker] = true
          memory["c" .. b.attacker] = math.min(5, (memory["c" .. b.attacker] or 0) + 1.5)
          under_attack = year < P.siege_until
        end
        memory["a" .. b.attacker] = math.max(b.attackers, memory["a" .. b.attacker] or 0)
      end
    end
  end
end

local function skill_value(g) return g.skill + g.speed * 0.3 + (g.morale - 100) * 0.7 end

-- Expected profit of sending n soldiers under g to t.
local NITWIT = { 1 }
local function profit(t, g, n)
  local total, start = 0, n
  local mine = me.sciences.military.value
  if t.border > 0 then  -- first the army that will meet us at the border
    local left, foes = battle(n, g.known, g.morale, mine, t.border, t.commander, 90, t.military, g.speed < 50)
    if left > 0 then total = P.shield * (t.border - foes) * t.cell end
    if foes > 0 or left < 1 then return total - (n - left) * 100 * P.life - t.cost end
    n = left
  end
  for _, case in ipairs(t.cases) do
    if case.p > 0 then
      local left, foes = battle(n, g.known, g.morale, mine, case.n, NITWIT, 100, t.military, false)
      local gain = 0
      if foes == 0 then
        local cells = math.min(captured(g.speed, left), t.area)
        gain = cells * t.cell + (cells >= t.area and P.last_blow * cell_income or 0)
      end
      total = total + case.p * (gain - (start - left) * 100 * P.life)
    end
  end
  return total - t.cost
end

-- 0: calm, 1: this neighbour has attacked us year after year.
local function siege(id) return clamp((memory["c" .. id] or 0) - P.siege_from, 0, 1) * clamp((P.siege_until - year) / 5, 0, 1) end

local function look_at_targets()
  local prior = P.guards_early + (P.guards_late - P.guards_early) * clamp((year - 10) / 50, 0, 1)
  local crowded = me.peasants >= me.area * 1.05
  local T = math.min(P.land_years, years_left + 1)
  local targets = {}
  for _, n in ipairs(around) do
    local home = memory["h" .. n.id]
    local guess = prior * n.population
    if home then guess = (guess + home) / 2; memory["h" .. n.id] = home * 0.7 end
    targets[#targets + 1] = {
      border = whole((memory["a" .. n.id] or 0) * P.march_again), commander = known_orders(P.foe_skill, 90),
      id = n.id, area = n.area, military = me.sciences.military.value * P.foe_military,
      cases = {
        { p = P.chance_none, n = 0 },
        { p = 1 - P.chance_none - P.chance_many, n = whole(guess) },
        { p = P.chance_many, n = whole(guess * P.many) },
      },
      cell = cell_income * T * (1 + P.revenge * siege(n.id)) * (crowded and 1 or P.empty)
        * (1 + P.grudge * (1 - n.attitude / 100)),
      cost = n.anger == 0 and n.attitude > 50 and P.new_enemy * harvest * 0.1 or 0,
    }
  end
  return targets
end

-- The best use of armies of the given size: a list of attacks and their profit.
local function plan_war(targets, each, parts, free, known)
  local used, taken, sum, list = {}, {}, 0, {}
  for _ = 1, parts do
    local b, bt, bg = 0
    for ti, t in ipairs(targets) do
      if not taken[ti] then
        for gi = 1, math.min(#free, 3) do
          if not used[gi] then
            local key = ti * 8 + gi
            local v = known[key]
            if not v then v = profit(t, free[gi], each); known[key] = v end
            if v > b then b, bt, bg = v, ti, gi end
          end
        end
      end
    end
    if not bt then return 0, list end
    used[bg], taken[bt] = true, true
    sum = sum + b
    list[#list + 1] = { target = targets[bt].id, general = free[bg], n = each }
  end
  return sum, list
end

local function set_army(id, n) game.set_troops(id, (n + 2) // 3, (n + 1) // 3, n // 3) end

local function soldier_wages(n) return n > game.max_soldiers and math.huge or game.soldier_wages(math.max(0, n)) end
local function scientist_wages(n) return n > game.max_scientists and math.huge or game.scientist_wages(math.max(0, n)) end

-- How many soldiers should stay at home under g, given what neighbours may send.
local function guard_size(g, budget, spare)
  local raids = {}
  local late = clamp((year - 25) / 45, 0, 1)
  for _, n in ipairs(around) do
    local seen = memory["a" .. n.id]
    local danger = siege(n.id)
    local growth = 1 + (P.siege_growth - 1) * danger
    local usual = (P.raid_size_early + (P.raid_size_late - P.raid_size_early) * late) * n.population
    local size = whole(math.max((seen or 0) * growth, usual))
    local p
    if seen then
      p = P.raid_again + (P.siege_again - P.raid_again) * danger
    else
      p = (P.raid_early + (P.raid_late - P.raid_early) * late) * clamp((year - P.raid_year) / 10, 0, 1)
        * (1.5 - n.attitude / 100)
    end
    if size > 3 and p > 0.01 then raids[#raids + 1] = { n = size, p = p, tough = danger > 0 } end
  end
  if #raids == 0 then return 0 end

  local casual, tough = known_orders(P.raid_skill, 90), known_orders(P.siege_skill, 90)
  local mine = g and known_orders(g.skill, g.morale) or NITWIT
  local prepared = g ~= nil and g.speed > P.raid_speed
  local power = me.sciences.military.value
  local worth = cell_income * math.min(P.land_years, years_left + 1)
    * (P.land_lost + (P.siege_land - P.land_lost) * worst)
  local best, bn = nil, 0
  local most = math.min(spare, whole(math.max(0, budget * P.war_budget) ^ (1 / 1.8)), game.max_soldiers)
  for i = -1, 8 do
    local n = i < 0 and 0 or whole(most * 0.7 ^ i)
    local v = -game.soldier_wages(n) - math.max(0, n - me.soldiers) * 100 * P.recruiting
    for _, r in ipairs(raids) do
      local left, foes = battle(r.n, r.tough and tough or casual, 90, power * P.foe_military, n, mine,
        g and g.morale or 100, power, prepared)
      if foes == 0 then v = v - r.p * math.min(me.area, captured(P.raid_speed, left)) * worth end
    end
    if not best or v > best then best, bn = v, n end
  end
  return bn
end

function play()
  year = game.year
  years_left = game.last_year - year
  around = game.neighbours()
  if #around == 0 then return end
  prepare_orders()
  game.sow(game.own().sowable)
  game.sell_grain(game.own().grain)
  me = game.own()
  generals = game.generals()
  cell_income = me.sciences.agrarian.value * me.sciences.financial.value
  harvest = me.sown * cell_income
  remember()

  worst = 0
  for _, n in ipairs(around) do worst = math.max(worst, siege(n.id)) end
  local saving = hire() or 0
  local put_aside = math.min(saving, me.money * 0.6)
  local money = me.money - put_aside
  local budget = money + harvest * P.budget

  local free = {}
  for _, g in ipairs(generals) do
    if g.skill >= P.least_skill and g.morale >= 50 then free[#free + 1] = g; g.known = known_orders(g.skill, g.morale) end
  end
  table.sort(free, function(a, b) return skill_value(a) > skill_value(b) end)

  local spare = me.peasants - me.area * P.labour + me.soldiers
  -- The keeper guards the country, the others are free to attack.
  local keeper, kv
  for i, g in ipairs(free) do
    local v = g.skill * 0.7 + g.speed * P.keeper_speed
    if (i > 1 or #free == 1) and (not kv or v > kv) then keeper, kv = i, v end
  end
  local guard = guard_size(keeper and free[keeper], budget, spare)
  keeper = keeper and guard >= 5 and table.remove(free, keeper) or nil

  local targets = look_at_targets()
  local best, soldiers, plan = 0, 0, {}
  if (year >= P.war_year or under_attack) and #free > 0 then
    -- Nine sizes, up to the largest army that can be paid.
    local most = math.min(spare, math.max(0, budget * P.war_budget) ^ (1 / 1.8), game.max_soldiers)
    for i = 8, 0, -1 do
      local each, known = whole(most * 0.64 ^ i), {}
      for parts = 1, math.min(3, #targets, #free) do
        local n = whole(each * parts + guard)
        local cost = soldier_wages(n) - soldier_wages(guard) + math.max(0, n - me.soldiers) * 100 * P.recruiting
        if n > spare or soldier_wages(n) + math.max(0, n - me.soldiers) * 100 > budget * P.war_budget then break end
        local v, p = plan_war(targets, each, parts, free, known)
        if v - cost > best then best, soldiers, plan = v - cost, n, p end
      end
    end
  end
  soldiers = math.max(soldiers, guard)
  while soldiers > 0 and soldier_wages(soldiers) + math.max(0, soldiers - me.soldiers) * 100 > budget * P.war_budget do
    soldiers = whole(soldiers * 0.8)
  end
  soldiers = math.min(soldiers, me.soldiers + me.peasants)

  for _, n in ipairs(around) do game.set_troops(n.id, 0, 0, 0) end
  game.set_troops(me.id, 0, 0, 0)
  if soldiers < me.soldiers then game.dismiss_soldiers(me.soldiers - soldiers)
  elseif soldiers > me.soldiers then
    local extra = math.min(soldiers - me.soldiers, whole(me.money / 100))
    if extra > 0 then game.recruit_soldiers(extra) end
  end
  me = game.own()
  soldiers = me.soldiers
  budget = me.money - put_aside + harvest * P.budget - soldier_wages(soldiers)

  local list = science_list(soldier_wages(soldiers) + harvest * 0.1)
  local n = wanted_scientists(list, math.min(budget, harvest * (P.science_share + (P.siege_science - P.science_share) * worst)))
  for _, name in ipairs(SCIENCES) do game.set_scientists(name, 0) end
  if n < me.scientists * 0.95 then game.dismiss_scientists(me.scientists - n)
  elseif n > me.scientists then
    local extra = math.min(n - me.scientists, whole(math.max(0, me.money - put_aside) / 100))
    while extra > 0 and scientist_wages(me.scientists + extra) + extra * 100 > budget do extra = whole(extra * 0.8) end
    if extra > 0 then game.recruit_scientists(extra) end
  end
  me = game.own()
  local idle, work = me.scientists, me.sciences.scientific.value
  for _, x in ipairs(list) do
    local k = math.min(idle, whole(x.need / work) + 1)
    if k > 0 then game.set_scientists(x.name, k); idle = idle - k end
  end

  -- Posts
  for _, g in ipairs(generals) do
    game.set_general(g.id, (g.morale < P.rest or g.skill >= 100) and "rest" or "study")
  end
  local left, busy = soldiers, {}
  for _, a in ipairs(plan) do
    local k = math.min(left, a.n)
    if k > 0 then
      set_army(a.target, k)
      game.set_general(a.general.id, "attack", a.target)
      busy[a.general.id] = true
      left = left - k
    end
  end
  if left > 0 then
    set_army(me.id, left)
    if keeper and left >= 10 then game.set_general(keeper.id, "defend", me.id) end
  end
end
