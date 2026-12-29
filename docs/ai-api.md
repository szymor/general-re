# Writing a computer player

A computer player is a Lua 5.4 script with a function `play()`. The game calls it once a year for each country that uses the script. [example.lua](../ai/scripts/examples/example.lua) is a complete small player; [classic.lua](../ai/scripts/shared/classic.lua) contains what the two original ones share. [strategist.lua](../ai/scripts/strategist.lua) is the strongest one.

```lua
function play()
  game.sow(game.own().sowable)
  game.sell_grain(game.own().grain)
end
```

Try it with `general-cli --scripts my_folder --ai my_player,advanced --verbose`, where `my_folder` holds `my_player.lua`.

**Folders.** Every script directly in the folder is offered as a computer player. Scripts in subfolders are not: put there what several players share. A script with the name of a supplied one (`advanced`, `standard`, `strategist`, `shared/classic`) replaces it.

## Rules for scripts

- A script sees what a human in its place would see, and has the same limits.
- It starts afresh every year. Only the table `memory` is kept, and saved with the game. It holds up to 200 numbers with names of up to 64 characters.
- **If the script fails, everything it did that year is undone and the country passes.** Reasons are an error, 50 million instructions, 10 seconds or 8 MB of memory.
- There is no access to files, the network, the system or other scripts' data. In network games only the server's operator can install scripts.
- Available from Lua: the basic functions except those that load code or change tables' behaviour, `math`, `table` without `move`, and `string` without pattern matching. `pcall` is missing too.
- `math.random` uses the game's own random numbers, so a game can be repeated exactly.
- `require("name")` loads another installed script, `require("folder/name")` one in a subfolder. `print` writes to the log, up to 200 lines a year.

## Looking

| Constant | Meaning |
|---|---|
| `game.year`, `game.last_year` | Current year; the game ends in the last one |
| `game.map_width` | The map has this many cells squared |
| `game.countries`, `game.alive` | Countries at the start and now |
| `game.recruit_cost`, `game.max_scientists`, `game.max_soldiers` | |
| `game.hiring` | `min_` and `max_` of `age`, `skill`, `grade`, `speed` |
| `game.battle_orders[i]` | `skill`, `general_morale`, `soldiers_morale` needed; `damage[enemy order].knights`, `.archers`, `.cavalry`; `morale_gain` (own soldiers) and `morale_loss` (the enemy's) in the same form |

**`game.own()`** returns a new table. Call it again after giving orders to see the changes.

| Field | Meaning |
|---|---|
| `id`, `personality` | Number of the country; 1 to 3 |
| `area`, `land_gained`, `destroyed`, `times_attacked` | |
| `population`, `peasants`, `scientists`, `soldiers` | |
| `idle_scientists`, `unassigned_soldiers` | Included in the numbers above |
| `money`, `grain`, `sown`, `sowable` | `sowable`: cells that can be sown now |
| `max_generals` | |
| `sciences.NAME` | `level`, `value`, `progress`, `needed`, `scientists`. Names: `urban`, `demographic`, `agrarian`, `financial`, `military`, `scientific` |

**`game.neighbours()`** returns a list. Each entry has `id`, `area`, `population`, `strength` (relative to yours), `borders`, `destroyed`, `times_attacked`, and your `attitude` (0 to 100) and `anger` towards it.

**`game.generals()`** returns a list of your generals: `id`, `age`, `speed`, `skill`, `morale`, `grade`, `duty`, `target` (0: none).

**`game.battles()`** returns a list of last year's battles in their order. Every entry has `attacker` and `defender`. Battles of your own country also have `result` (`"attacker won"`, `"defender won"`, `"draw"`), `border` (1: at the border, 0: at the defender's home), `prepared` (1: damage to the defender was halved), `attackers`, `defenders`, `attackers_left`, `defenders_left`, `attacker_morale`, `defender_morale`, `rounds` and `land`.

| Function | Result |
|---|---|
| `game.troops(country)` | Your knights, archers and cavalry there; your own number means home defence |
| `game.scientist_wages(n)`, `game.soldier_wages(n)` | Yearly wages for that many people |
| `game.price(age, skill, grade, speed)` | Price of a general |

## Orders

Each returns `true`, or `nil` and the reason, such as `"not enough money"`. A refused order changes nothing. Wrong types and fractions are errors.

| Function | Effect |
|---|---|
| `game.sow(cells)` | |
| `game.sell_grain(n)`, `game.buy_grain(n)` | |
| `game.recruit_scientists(n)`, `game.recruit_soldiers(n)` | From peasants |
| `game.dismiss_scientists(n)`, `game.dismiss_soldiers(n)` | Only idle or unassigned ones |
| `game.set_scientists(science, n)` | New total for that science |
| `game.set_troops(country, knights, archers, cavalry)` | New totals at that post |
| `game.hire_general(age, skill, grade, speed)` | |
| `game.dismiss_general(id)` | |
| `game.set_general(id, duty, target)` | `"defend"` or `"attack"` with a country, `"rest"` or `"study"` without. Replaces the general who held that post |

Unlike a human's turn, a script's turn does not divide armies evenly or send unassigned soldiers home by itself. Soldiers left unassigned do not defend the country.
