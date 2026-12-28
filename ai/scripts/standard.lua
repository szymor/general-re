-- Computer player "standard" of The General 4.5h.
local classic = require("shared/classic")

-- Generals it looks for, in this order. r is a random number from 0 to 9.
local wanted = {
  { age = 30, skill = 30, grade = 3, speed = 80, spread = true, chance = 0.9 },
  { age = 25, grade = 4, speed = 70, spread = true, chance = 0.9 },
  { age = 20, grade = 3, speed = 100, chance = 0.7, at_least = 4 },
  { age = 15, grade = 2, speed = 100, chance = 0.5, at_least = 3 },
  { age = 15, grade = 5, speed = 1, chance = 0.2, at_most = 3 },
  { age = 25, grade = 4, speed = 46, spread = true, chance = 0.9 },
  { age = 25, grade = 4, speed = 27, spread = true, chance = 0.9 },
  { age = 20, grade = 3, speed = 21, spread = true, chance = 0.9 },
  { age = 15, grade = 2, speed = 30, spread = true, chance = 0.8, at_least = 2 },
  { age = 20, grade = 3, speed = 11, spread = true, chance = 0.9 },
  { age = 15, grade = 2, speed = 20, spread = true, chance = 0.7, at_least = 2 },
  { age = 20, grade = 3, speed = 7, spread = true, chance = 0.8 },
}

function play()
  classic.play(wanted)
end
