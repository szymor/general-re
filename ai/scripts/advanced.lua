-- Computer player "advanced" of The General 4.5h. It differs from "standard" only in the
-- generals it hires: it prefers older ones who learn slowly but are very fast.
local classic = require("shared/classic")

local wanted = {
  { age = 30, skill = 30, grade = 3, speed = 80, spread = true, chance = 0.9 },
  { age = 25, grade = 4, speed = 70, spread = true, chance = 0.9 },
  { age = 35, grade = 2, speed = 100, chance = 0.7, at_least = 4 },
  { age = 40, grade = 2, speed = 100, chance = 0.9, at_least = 3 },
  { age = 15, grade = 5, speed = 1, chance = 0.2, at_most = 3 },
  { age = 25, grade = 4, speed = 46, spread = true, chance = 0.9 },
  { age = 25, grade = 4, speed = 27, spread = true, chance = 0.9 },
  { age = 20, grade = 3, speed = 21, spread = true, chance = 0.3 },
  { age = 35, grade = 2, speed = 90, spread = true, chance = 0.8, at_least = 2 },
  { age = 20, grade = 3, speed = 1, spread = true, chance = 0.5 },
}

function play()
  classic.play(wanted)
end
