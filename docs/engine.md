# Engine and computer players: comparison with the original

The engine follows [mechanics.md](mechanics.md). This page says how that was checked and where the port differs from version 4.5h.

## Results

The original's code was run and its state recorded before and after each part of a year. The port then started each part from the same state.

| Compared | Amount | Result |
|---|---|---|
| Generals, battles, land, destruction | about 2,100 years | identical, apart from death ages in years when a country fell |
| Harvest, population, science, wages | about 2,100 years | identical |
| Computer players' decisions, including every random number | about 18,000 turns | identical, apart from ties (below) |

The games had 2 to 20 countries on maps 50 to 100 wide, with both computer players and both rule options.

**Ties.** In about 60 years a computer player had two equally good generals or victims. The original compares a number of 80 bits with one rounded to 64 bits, so its choice there is accidental. The port always takes the first. The test recognises ties by recalculating the values and accepts nothing else.

### Complete games

Playing whole games also covers what is not compared directly, such as map generation. 200 games each, 50 × 50 map, 12 countries, standard player:

| | Median last year | Range | Wins by personality 1/2/3 |
|---|---|---|---|
| Original | 80 | 66-104 | 53 / 108 / 39 |
| Port, original behaviour | 79 | 68-99 | 56 / 106 / 38 |
| Port, with corrections | 79.5 | 69-106 | 57 / 96 / 47 |

60 games each with corrections:

| Countries, player | Median last year | Range | Wins by personality 1/2/3 |
|---|---|---|---|
| 6, advanced | 81.5 | 73-113 | 17 / 28 / 15 |
| 6, standard | 86 | 71-120 | 17 / 24 / 18, one draw |
| 12, advanced | 78 | 66-94 | 15 / 30 / 15 |
| 12, standard | 81.5 | 70-96 | 11 / 34 / 15 |

In 60 mixed games the advanced player won 27 and the standard one 33, so "advanced" is not clearly stronger. No supplied script failed in any game.

### Strategist

`strategist` is new, not from the original game. It gets no advantage: the same rules and limits, and only what a human in its place would see. Its numbers were tuned in thousands of games. The results below are from maps that were not used for tuning, with one Strategist against otherwise only the player named:

| Countries, world, width | Opponents | Games | Won by Strategist | Even share |
|---|---|---|---|---|
| 2, round, 70 | advanced | 200 | 99% | 50% |
| 2, square, 70 | advanced | 100 | 98% | 50% |
| 6, round, 70 | advanced | 100 | 72% | 17% |
| 10, round, 80 | advanced | 200 | 57.5% | 10% |
| 10, square, 80 | advanced | 80 | 56% | 10% |
| 10, round, 80 | standard | 60 | 55% | 10% |
| 20, round, 100 | advanced | 40 | 45% | 5% |

Against two experimental scripts that attack from the first years, it won 77% and 70% of 60 duels each, and neither won any of 20 games against nine Strategists. Twenty Strategists together need less than 0.1 seconds a year.

To repeat the fourth row (A stands for `advanced`):

```sh
A=advanced; build/tools/cli/general-cli --world round --width 80 --countries 10 --games 200 --seed 5000001 --ai strategist,$A,$A,$A,$A,$A,$A,$A,$A,$A
```

## Differences from version 4.5h

| Difference | Reason |
|---|---|
| Attacks without soldiers do nothing | Bugs 1 and 2 |
| A rested general switches to study | Bug 3 |
| One score rule everywhere | Bug 6 |
| Computer players hire within the limits for humans | Bug 16 |
| The largest possible purchase of grain never costs more than the country has | Bug 12 |
| Everything a destroyed country owned is cleared, and its generals' places are redrawn | Leftovers had no effect on play. This changes later random numbers |
| A map from the same random seed differs | Same method, not the same sequence of random numbers |
| No cheat check | Orders are checked by the engine instead |

`Rules::compatibility` switches the first two and the hiring limits back to the original's behaviour. The tests use it.

**Precision.** The original calculates with 80-bit numbers. Visual C++ and ARM processors have only 64 bits, so a rounded result may rarely differ by one there. Games stay fair and playable, but a comparison between platforms need not be exact. In network games only the server calculates, so players cannot drift apart. Only Linux on x86 has been built and tested so far.

## Command line

```sh
cmake -S . -B build && cmake --build build
ctest --test-dir build -j4
build/tools/cli/general-cli --verbose
build/tools/cli/general-cli --games 60 --countries 12 --ai advanced,standard
```

`--help` lists all options. Results depend only on the options, not on the number of processors.

Lua 5.4 is taken from the system if it is installed. Otherwise CMake downloads its source code; that path has not been tried yet and belongs to stage 7.
