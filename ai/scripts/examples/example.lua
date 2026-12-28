-- A small computer player that shows how to use the API (docs/ai-api.md).
-- Its plan: feed the people, keep an army it can pay, and attack its smallest neighbour.

function play()
  -- Sow all land, keep nothing back, and sell the rest of the grain.
  game.sow(game.own().sowable)
  game.sell_grain(game.own().grain)

  -- Hire one general as soon as it is affordable.
  local me = game.own()
  local generals = game.generals()
  if #generals == 0 and game.price(30, 1, 3, 20) <= me.money then
    game.hire_general(30, 1, 3, 20)
    generals = game.generals()
  end

  -- Wages rise faster than the number of people, so grow in small steps.
  me = game.own()
  local income = me.sown * me.sciences.agrarian.value * me.sciences.financial.value
  local function can_recruit(wages)
    return wages < income / 3 and game.own().money >= 10 * game.recruit_cost and game.own().peasants >= 10
  end
  while can_recruit(game.scientist_wages(game.own().scientists)) and game.recruit_scientists(10) do end
  while can_recruit(game.soldier_wages(game.own().soldiers)) and game.recruit_soldiers(10) do end

  -- Divide the scientists evenly.
  local each = game.own().scientists // 6
  for name in pairs(me.sciences) do game.set_scientists(name, 0) end
  for name in pairs(me.sciences) do game.set_scientists(name, each) end

  -- Find the smallest neighbour.
  local target
  for _, n in ipairs(game.neighbours()) do
    if not target or n.area < target.area then target = n end
  end

  -- Attack it when the general is ready, otherwise let him study or rest.
  local general = generals[1]
  if not (general and target) then return end
  if general.skill >= 30 and general.morale >= 60 then
    local a, b, c = game.troops(target.id)
    local soldiers = a + b + c + game.own().unassigned_soldiers
    game.set_troops(target.id, soldiers // 3, soldiers // 3, soldiers // 3)
    game.set_general(general.id, "attack", target.id)
  else
    game.set_general(general.id, general.morale < 60 and "rest" or "study")
  end
  memory.attacks = (memory.attacks or 0) + 1
end
