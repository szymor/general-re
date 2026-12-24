# Suspected bugs and contradictions

Nothing here is changed without your decision. "Keep" means the port behaves like version 4.5h.
Rules are explained in [mechanics.md](mechanics.md).

**Evidence:** *tested* = observed when running the original's own code; *read* = found in the program code.

## Decided on 2026-12-24

| # | Behaviour | Effect on play | Evidence | Suggestion | Decision |
|---|---|---|---|---|---|
| 1 | An attack order with no soldiers swaps the target's home army and its army on that border, and does not swap them back. Happens when the target has no general on that border | The target's home defence is emptied, so an attacker from another side should meet little or no resistance. It costs only a general's order, so players can exploit it. In a test, 487 soldiers moved from home to the border | tested: 63 of 150 random cases. The others should be targets with a border general or without home soldiers; not checked one by one | **Fix**: an attack without soldiers does nothing | **Fix** |
| 2 | The same order also makes the target angrier, as if attacked | Worsens relations although no battle takes place | tested | **Fix** together with 1 | **Fix** |
| 3 | A general who rests until morale 100 keeps resting. The readme says he switches to study; the code sets *rest* again. `0x502d5e` | Generals waste years unless the player checks them | tested | **Fix**, as the authors intended | **Fix** |
| 4 | Prepared defence halves damage (factor 2). Help says 1.5, readme says 1.75 | Defence is stronger than documented | tested | **Keep 2**: probably a later balance change | **Keep** |
| 5 | Attacking costs the general 10 morale at home and 5 at the border. Help says the border costs 5 *more* | Border battles are less tiring than documented | tested | **Keep**, correct the help | **Keep** |
| 6 | After a game, the graph window and the XML export always divide the score by saves + 1. The Hall of Fame does so only on Expert, as the help says | Two different scores for the same Training or Normal game | read `0x50c7d4`, `0x51ae40`, `0x50eb34` | **Fix**: use the Hall of Fame rule everywhere | **Fix** |
| 7 | A general whose army is destroyed before his own turn neither ages nor recovers that year | Small. A beaten old general may live a year longer | tested | **Keep** | **Keep** |
| 8 | Being short of even one coin of wages dismisses the whole group from its posts and kills at least one person | One coin can empty every border before the next year | tested | **Keep**: harsh but consistent; the port should warn clearly | **Keep, with a clear warning** |
| 9 | Population above the limit never shrinks | A country that loses land keeps all its people | tested | **Keep** | **Keep** |

## For information

Accepted together with the list above.

| # | Finding | Plan |
|---|---|---|
| 10 | The function for the cost of soldiers and scientists receives the science value but ignores it; the cost is always 100. The help also says 100 | Keep 100 |
| 11 | Computer players calculate a flag (`0x53ab41`) that nothing reads, probably an unfinished idea | Leave out |
| 12 | Buying the maximum amount of grain can cost one coin more than you have, because of rounding; money is then set to 0 | Limit the amount correctly |
| 13 | If the game thinks it is being cheated, it fills all countries with random values and closes. `0x51f358` | Not ported; the server checks orders instead |
| 14 | Some battle descriptions contain ethnic insults | **Keep the original texts unchanged** (your decision, 2026-12-24) |

## Found during stages 2 and 3

| # | Behaviour | Effect on play | Evidence | Suggestion | Decision |
|---|---|---|---|---|---|
| 15 | With *die after move* on, an old general does not act before he dies, although the option's name suggests it. His order is skipped; he only stays with his army until the end of the year | An attack ordered in his last year does not take place. Players get no warning | tested | **Keep**, and explain it in the option's description. A fix would change the balance of late games slightly | **Keep** (2026-12-24); explain it in the option's description in stage 4 |
| 16 | Computer players can hire generals outside the limits for humans: skill 31 and speed 0. A general with speed 0 never acts, ages or dies | Rare and small | tested | **Fix**: same limits for everyone | **Fix** (2026-12-24) |

## Not a bug

- **Computer players do not cheat.** I found no use of a human's orders, enemy armies or other information a neighbour cannot see. Difficulty levels do not make them stronger either.
