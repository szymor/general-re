# Game mechanics of The General 4.5h

Status: **for your review** (stage 1 gate in [plan.md](plan.md)). Suspected bugs are listed in [bugs.md](bugs.md) and described here as they behave today.

## How sure this is

| Mark | Meaning |
|---|---|
| ✔ | Tested: a separate implementation gave the same results as the original's own code, run directly on random inputs |
| ● | Read in the program code, not tested separately |
| ? | Uncertain; the reason is given |

Tests so far, all without a mismatch after corrections: 20,000 general prices, 300 land captures, 718 yearly economy updates, 2,012 battles, plus 150 attacks without soldiers. The tools are in [tools/original](../tools/original/README.md). In 160 complete games between computer players, every game ended with a single winner.

Numbers such as `0x502a34` are addresses in `general.exe`.

**Rounding.** *Trunc* drops the fraction. *Round* goes to the nearest integer, and halves go to the even one. *Random* is a uniform fraction from 0 up to 1, *Random(n)* a whole number from 0 to n-1.

## 1. The game in short

2-20 countries share a square map. (The port can also join its edges to a globe: every cell keeps its size and its four neighbours, and no country holds a corner. All other rules are the same.) Each year every country runs its economy, science and army; then all orders are carried out together. The game ends when:

- one country owns the whole map, or
- no human player is left, or
- year 120 is reached: a draw. ● `0x51fac0`

## 2. New game ● `0x5202b0`

Settings: map side W from 50 to 100, number of countries N from 2 to 20, number of human players. Defaults are W = 100, N = 20.

| Per country | Start value |
|---|---|
| Land | W²/N cells, the remainder spread one cell each |
| Peasants | Round(W²/N / 1.1) |
| Grain | twice the peasants |
| Money, soldiers, scientists, generals | 0 |
| Attitude to every other country | 100 (best) |

Computer countries get a personality 1, 2 or 3. The first country's is random and the rest follow in turn.

First discovery cost for every science: c = Trunc(W²/N / 5); if c > 100 then c = Trunc(c/3 + 100). The constant **K = c/5** is used for later costs.

### Map generation ● `0x4f0298`

1. Place one random seed per country, at least a minimum distance apart. The distance shrinks after failed attempts. `0x4eeab4`
2. Countries take turns growing into a random neighbouring free cell. `0x4eed20`
3. Oversized countries pass cells to neighbours until areas are close. `0x4eee78`
4. Five smoothing passes exchange border cells. `0x4ef4a4`
5. Final exact balancing. `0x4ef0e0`

✔ Generated areas in the test games differed by at most two cells. The port will follow these steps, but need not produce the same map from the same seed.

Two countries are neighbours if any of their cells share a side.

## 3. Order of a year ● `0x51f358`

1. Each human plays in turn. At the end, soldiers left without a post join home defence, and every group is divided evenly into knights, archers and cavalry (any remainder in that order). `0x507d00`
2. All computer players decide (section 9).
3. History for the graphs is recorded.
4. Generals act (section 6), including all battles.
5. For each country: harvest, population growth, science, wages.
6. The year increases and the end of the game is checked.

So land won this year already counts for population growth, but wages are paid after the battles, for the survivors only.

## 4. Economy

### Player actions ●

| Action | Rule |
|---|---|
| Sow | Up to *sowable* cells; each costs *agrarian* grain. sowable = min(area, peasants) − already sown, at most Trunc(grain / agrarian), at least 0. `0x507c90` |
| Sell grain | Round(amount × financial). Warns if land is still unsown. `0x528040` |
| Buy grain | Round(amount × financial × 2). `0x52aa84` |
| Recruit scientists or soldiers | 100 each. `0x5069c4` |
| Dismiss | Idle scientists or unassigned soldiers become peasants. No refund |

The interface allows at most 40,000 scientists and 40,000 soldiers. The `>` button picks the largest number whose wages can be paid from the money left plus half the coming harvest. `0x526d68`

### Yearly update ✔

**Harvest** `0x501b44`: sown land is limited to the area still owned, then grain += 2 × Trunc(sown × agrarian). Half of it is needed to sow the same land again.

**Population** `0x5019a4`: total T = peasants + scientists + soldiers, growth = Round(T × demographic / 100 + 1), limit = area × urban.

- T + growth ≤ limit: peasants += growth.
- otherwise, if T < limit: peasants rise until the total equals Round(limit).
- T already at or above the limit: no growth, but no loss either.

**Wages** `0x501fe4`: first scientists, Trunc(n^1.6), then soldiers, Trunc(n^1.8). Large staffs are therefore disproportionately expensive:

| n | Scientists | Soldiers |
|---|---|---|
| 10 | 39 | 63 |
| 50 | 522 | 1,143 |
| 200 | 4,804 | 13,862 |
| 1,000 | 63,095 | 251,188 |

If money is short:

1. All grain above the seed reserve is sold. Reserve = Trunc(sowable × agrarian + 1).
2. If that is still too little, money becomes 0, all of that group lose their posts, and Trunc(n × (1 − paid/needed)) + 1 of them die.

## 5. Sciences ✔ `0x501ca4`

| # | Science | Start | Step s | Effect |
|---|---|---|---|---|
| 0 | Urban | 1 | 0.07 | People per cell |
| 1 | Demographic | 3 | 0.2 | Growth in percent |
| 2 | Agrarian | 1 | 0.05 | Grain sown per cell; harvest is double |
| 3 | Financial | 10 | 0.5 | Price of grain |
| 4 | Military | 100 | 10 | Strength of soldiers in attack and defence |
| 5 | Scientific | 1 | 0.1 | Work per scientist |

Each year, progress = Trunc(progress + assigned scientists × scientific value). When progress reaches the cost:

- level L rises by one and the cost is subtracted; the rest is kept
- value += s + L × s/5, so later levels bring more
- cost = Round(L × K/1.2 + cost + K)

A science can gain only one level per year. Sciences are processed in the order above, so a new Scientific level helps from the next year.

## 6. Generals

| Property | Range when hired | Role |
|---|---|---|
| Age | 15-60 | Dies some time after 60 |
| Skill | 1-30 | Unlocks battle orders |
| Grade | 2-5 | Skill gained per year of study |
| Speed | 1-100 | Turn order, prepared defence, land captured |
| Morale | 100 | Unlocks battle orders; is the soldiers' starting morale |

**Limit** ● `0x52bcfc`: fewer than 10 generals, and fewer than number of neighbours + 2.

**Price** ✔ `0x505648`:

Round( W²/N × (skill+1)/4 × G / (age/15) × (Trunc((0.3 × speed)^1.15) + 1) ), with G = 1, 3, 9, 18, 36 for grades 1-5. N is the starting number of countries.

**Death age** ● `0x5012cc`: 60 + r, where r = Random(40). With probability 1/2 r is divided by 3; otherwise, again with probability 1/2, by 2. Half of all generals therefore have a death age of 68 or less, and die in the year after it. A new general starts with the order *study*.

### Yearly turn ✔ `0x502a34`

Generals act from highest to lowest speed; equal speed goes to the lower slot number. A general older than his death age dies and **no longer acts, whichever option is chosen**. With *die after move* off he dies when his turn comes, so an army attacked later in the year has no general. With it on he stays with his army, which he can still lead in defence, and dies at the end of the year (bug list, item 15). Any other general ages one year and:

| Order | Effect |
|---|---|
| Rest | morale +5; from 96 it becomes 100 |
| Study | skill + grade. If that would exceed 100, skill is 100 and a general with morale below 100 switches to rest |
| Defend | morale −3 |
| Attack | battle, section 7 |

A defending general whose army is destroyed before his own turn loses that turn: no ageing and no rest that year.

A general whose assigned country is no longer a neighbour is set to rest, and his soldiers become unassigned.

## 7. Battles ✔ `0x502a34`

### Which armies meet

An attack from A on B:

1. If B has a **general on the border with A** (defending there, or himself about to attack A), a border battle is fought against that army. If A does not win it, the attack ends.
2. Otherwise, or after winning at the border, A fights B's **home defence**. Winning here captures land.

Soldiers on the border without a general do not fight. Soldiers at home without a general are led by *Nitwit*: skill 0, speed 1, morale 100, so he can only give order 1.

**Prepared defence**: if the defending general's order is *defend* and he is faster than the attacker, damage to his soldiers is **halved**.

### A battle

Soldiers' morale starts at their general's morale. The attacker moves first, then sides alternate for at most 20 rounds. If both armies survive, it is a draw and no land changes hands.

Each side's order depends on the opponent's last order, starting with order 1. **Choosing an order** `0x5045b0`: of those allowed, the one with the highest sum over troop types of (soldiers × damage + 1). Ties go to the higher number. If a side has fewer than 1/1.5 of the enemy's soldiers, orders 6 and 7 count 1000-fold.

| # | Order | Skill | General's morale | Soldiers' morale |
|---|---|---|---|---|
| 1 | Passive observation | 0 | 0 | 0 |
| 2 | Cautious advance | 10 | 10 | 5 |
| 3 | Wedge | 60 | 70 | 90 |
| 4 | All to attack | 30 | 50 | 95 |
| 5 | Organised attack | 100 | 60 | 90 |
| 6 | Hold defence | 40 | 20 | 30 |
| 7 | Active defence | 90 | 40 | 60 |
| 8 | Surround | 80 | 50 | 70 |

**Striking** `0x5047a0`, with t the attacker's soldiers of a type and m the military values:

- D = Σ t × damage × m(attacker) / 100, divided by 2 if the defence is prepared
- killed = Round(D / m(defender)), at least 1. Losses go one by one through knights, archers, cavalry
- striking side's morale += Σ Round(t × own gain) / own soldiers, up to 100
- struck side's morale −= Σ Round(t × enemy loss) / remaining soldiers, down to 0

### After a battle

| | Border battle | Home battle |
|---|---|---|
| Attacking general's morale | −5 | −10 |
| Defending general's morale | −5 | −5 |

Both generals gain Trunc(rounds / 2) skill, up to 100. A general whose army is destroyed is relieved of his post and rests.

### Damage tables (`dim.dat`)

Columns are the enemy's last order. Each entry is knights/archers/cavalry.

**Damage**

| Order given | vs 1 | vs 2 | vs 3 | vs 4 | vs 5 | vs 6 | vs 7 | vs 8 |
|---|---|---|---|---|---|---|---|---|
| 1 Passive observation | 1/3/1 | 1/3/1 | 2/2/2 | 3/1/2 | 2/1/2 | 1/1/1 | 1/1/1 | 2/2/2 |
| 2 Cautious advance | 5/5/5 | 5/5/5 | 4/2/3 | 6/6/6 | 4/4/4 | 4/4/4 | 3/3/3 | 5/5/5 |
| 3 Wedge | 8/5/4 | 12/5/4 | 12/4/4 | 20/8/8 | 8/5/5 | 7/6/5 | 5/4/3 | 12/5/5 |
| 4 All to attack | 10/7/11 | 12/7/14 | 8/3/9 | 16/10/18 | 10/7/11 | 8/3/9 | 6/3/7 | 12/8/14 |
| 5 Organised attack | 10/10/10 | 11/11/11 | 8/8/8 | 13/13/14 | 9/9/9 | 8/8/8 | 5/5/5 | 11/11/11 |
| 6 Hold defence | 1/5/1 | 4/7/4 | 3/4/3 | 6/7/6 | 4/5/4 | 1/3/1 | 1/3/1 | 2/4/2 |
| 7 Active defence | 1/5/1 | 4/8/4 | 3/4/3 | 6/7/6 | 4/5/4 | 1/3/1 | 1/3/1 | 3/6/3 |
| 8 Surround | 8/8/11 | 10/10/12 | 7/7/9 | 11/9/12 | 9/9/10 | 5/5/6 | 4/4/5 | 8/8/10 |

**Own soldiers' morale gain**

| Order given | vs 1 | vs 2 | vs 3 | vs 4 | vs 5 | vs 6 | vs 7 | vs 8 |
|---|---|---|---|---|---|---|---|---|
| 1 Passive observation | 1/3/1 | 1/3/1 | 1/1/1 | 3/1/2 | 2/1/2 | 1/1/1 | 1/1/1 | 1/1/1 |
| 2 Cautious advance | 5/5/5 | 5/5/5 | 4/2/3 | 6/6/6 | 4/4/4 | 5/5/5 | 5/5/5 | 5/5/5 |
| 3 Wedge | 10/8/8 | 14/8/8 | 14/8/8 | 17/8/8 | 12/8/8 | 10/8/8 | 10/8/8 | 14/8/8 |
| 4 All to attack | 5/4/6 | 5/4/6 | 5/2/6 | 5/4/6 | 5/3/6 | 5/3/5 | 5/3/5 | 5/4/6 |
| 5 Organised attack | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 |
| 6 Hold defence | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 |
| 7 Active defence | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 | 6/6/6 |
| 8 Surround | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 | 5/5/5 |

**Enemy soldiers' morale loss**

| Order given | vs 1 | vs 2 | vs 3 | vs 4 | vs 5 | vs 6 | vs 7 | vs 8 |
|---|---|---|---|---|---|---|---|---|
| 1 Passive observation | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 |
| 2 Cautious advance | 3/3/3 | 2/2/2 | 1/1/1 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 |
| 3 Wedge | 8/5/4 | 6/5/4 | 5/4/4 | 9/4/4 | 5/2/2 | 7/6/5 | 5/4/3 | 7/4/4 |
| 4 All to attack | 10/7/11 | 12/7/14 | 8/3/9 | 14/10/16 | 10/7/11 | 8/3/9 | 6/3/7 | 12/8/14 |
| 5 Organised attack | 10/10/10 | 11/11/11 | 8/8/8 | 13/13/14 | 9/9/9 | 8/8/8 | 5/5/5 | 11/11/11 |
| 6 Hold defence | 1/5/1 | 4/7/4 | 3/4/3 | 6/7/6 | 4/5/4 | 1/3/1 | 1/3/1 | 2/4/2 |
| 7 Active defence | 1/5/1 | 4/8/4 | 3/4/3 | 6/7/6 | 4/5/4 | 1/3/1 | 1/3/1 | 3/6/3 |
| 8 Surround | 8/8/11 | 10/10/12 | 7/7/9 | 11/9/12 | 9/9/10 | 5/5/6 | 4/4/5 | 8/8/10 |

## 8. Capturing land

**Number of cells** ✔ `0x5055d8`: start with c = 0.7 + speed/166. For every surviving attacker, c is multiplied by 0.9995 and added to the sum. The result is Trunc(sum), at most all the enemy's land.

| Surviving soldiers | Speed 1 | Speed 50 | Speed 100 |
|---|---|---|---|
| 100 | 68 | 97 | 127 |
| 500 | 312 | 442 | 576 |
| 1,000 | 555 | 787 | 1,024 |
| 3,000 | 1,096 | 1,555 | 2,022 |

**Which cells** ✔ `0x4efcc0`: layer by layer, starting from the winner's cells at the border.

1. Each layer collects the enemy cells that touch the previous one, looking left, up, down and right.
2. They are grouped by how many neighbouring cells belong to their own country (0 to 3), and those with the fewest are taken first.
3. If any cell has 0 or 1 such neighbours, only the cells with 0 or 1 are taken in this layer. This cuts off protruding land first.

Fewer cells than calculated are taken if the rest cannot be reached from the border.

**Destruction** ● `0x5050d4`: a country without land is out. Its generals, soldiers and money are lost. If the option *give population* is on, the winner gets its peasants (off by default, `0x537bd8`).

## 9. Attitudes and computer players

### Attitudes

Every country has an attitude from 0 (hostile) to 100 toward each other, shown as faces, and an *anger* counter. Humans' values are calculated too but only computer players act on them.

The face next to a country shows its attitude to you ● `0x530e35`, pictures 0 to 4 of `icons.bmp` as listed in `general.ini`: 80-100 grinning with sunglasses, 60-79 smiling, 40-59 blue and sad, 20-39 red and angry, 0-19 red with drooping eyes. The program has no names for them.

| Event (✔ except the last) | Change |
|---|---|
| Attack order against B | B's anger toward A +2 |
| A wins the border battle | B's anger toward A −2 |
| Each battle fought | B toward A −3 |
| A's army destroyed | A toward B −4 |
| A captures land | B toward A −3 more, A toward B −5, then B toward A by share of land lost, below |
| A destroys B | every living country's attitude to A is divided by 3 |

With q = Round(B's area before / (cells lost + 1)): q < 4 → −100; 4-5 → −35; 6-7 → −20; 8-10 → −7; above → −1.

Before the computer players' decisions each year ● `0x507f38`, every anger counter drops by 1 and the attitude falls by anger³. Neighbours are then judged by relative strength (theirs / own): above 1.2 → −2; above 1.6 → −4; above 1.8 → −6. If neither side is angry, weaker neighbours gain: below 1.01 → +5; below 0.7 → +10. Non-neighbours always recover by +5.

**Strength** `0x507da8` = area × (1 + min(2, population / area) / 2).

### What the computer knows ●

It uses area, population, attitudes, number of countries destroyed and number of attacks suffered of its **neighbours**. A human sees a neighbour's area and population too. I found no use of enemy armies, money, science levels or of the human's orders for the current year, so the claim in the help that it does not peek holds. It decides after the humans, but nothing it reads reveals their orders.

### Yearly decisions of a computer country ✔ `0x507f38`

The exact rules, in the original's order, are in [classic.lua](../ai/scripts/shared/classic.lua).

**1. Assess the situation**

| Flag | Set when |
|---|---|
| Threatened | a neighbour's relative strength is above 1.3 / 1.25 / 1.2 (personality 1 / 2 / 3); or before year 30, with less than an equal share of land, after having been attacked; or fewer than 20% of countries remain |
| Calm | no neighbour above 1.2 / 1.18 / 1.15, and not one of the other cases above; also not when, before year 30, it has less than an equal share |
| Dominant | at least 1.1 × the area of every neighbour, and at least an equal share |
| Overshadowed | some neighbour has more than 1.1 × its area |

**2. Shortage.** If it is threatened, overshadowed and below an equal share, and scientists' wages exceed half the value of the grain it can sow, it dismisses a tenth of its scientists, up to 10 times.

**3. Farming.** Sows everything it can, then sells all remaining grain.

**4. Generals**, with H = expected harvest value (sown × agrarian × financial):

- With fewer than 3 generals, and fewer than the number of neighbours that are hostile (attitude below 50) or stronger than 1.2: buys one at once, grade 3, as fast as it can afford.
- It may **save for a year**: money is set aside during step 5, so little is recruited. This happens only from year 2 to 84, when not threatened and there is room for a general. Conditions: with 10% chance, or if total wages are below H/1.5; and after year 20, or with at most as many generals as its personality number and a 50% chance; and scientists' wages above H/4.
- After saving, it may continue while a grade 4 general with speed 5 + year/2 is unaffordable.
- Otherwise it buys if it can afford a basic grade 4 general. Up to year 20 it needs fewer generals than its personality number and a 50% chance, unless it saved; with 4 or more generals it waits until year 21 and a larger budget.

The purchase tries this list from the top and takes the first that is affordable and passes its chance (r = Random(10)):

| Advanced AI: age, grade, speed, chance | Standard AI: age, grade, speed, chance |
|---|---|
| 30, 3, 80+r, 0.9 (skill 30) | 30, 3, 80+r, 0.9 (skill 30) |
| 25, 4, 70+r, 0.9 | 25, 4, 70+r, 0.9 |
| 35, 2, 100, 0.7, with ≥ 4 generals | 20, 3, 100, 0.7, with ≥ 4 generals |
| 40, 2, 100, 0.9, with ≥ 3 | 15, 2, 100, 0.5, with ≥ 3 |
| 15, 5, 1, 0.2, with ≤ 3 | 15, 5, 1, 0.2, with ≤ 3 |
| 25, 4, 46+r, 0.9 | 25, 4, 46+r, 0.9 |
| 25, 4, 27+r, 0.9 | 25, 4, 27+r, 0.9 |
| 20, 3, 21+r, 0.3 | 20, 3, 21+r, 0.9 |
| 35, 2, 90+r, 0.8, with ≥ 2 | 15, 2, 30+r, 0.8, with ≥ 2 |
| 20, 3, 1+r, 0.5 | 20, 3, 11+r, 0.9 |
| | 15, 2, 20+r, 0.7, with ≥ 2 |
| | 20, 3, 7+r, 0.8 |

Skill is 1 unless stated. If nothing in the list fits, it starts from age 30, grade 3 (sometimes 5), speed 0. It then improves the choice step by step and buys the last version it can afford:

| Property | Step |
|---|---|
| Skill | +5, only at speed 100, or at speed above 50 when fewer than 30% of countries remain |
| Grade | 2 → 3 with 20% chance, 3 → 4 with 30%, 4 → 5 with 5% |
| Age | −5, or −2 when at most 20% of countries remain; not below 15 |
| Speed | 90% chance of +1 + Trunc(year/20) + Random(Trunc(year/10)), up to 100 |


**This list is the only difference between the standard and the advanced AI** (`0x505724` and `0x5060dc`). The advanced one prefers older, slower-learning but very fast generals.

**5. Recruiting** `0x506a10`: peasants become scientists and soldiers one at a time until a share of the population is reached, money runs out, wages exceed the expected income, or fewer than area/1.5 peasants remain. No scientists are added while the present ones could finish every science in a year.

| Personality | Years | Scientists | Soldiers |
|---|---|---|---|
| 1 | 1-25 / 26-34 / 35-65 / 66-120 | 30% / 40% / 40% / 40% | s / s / 30% / 40% |
| 2 | 1-10 / 11-20 / 21-31 / 32-62 / 63-120 | 25% / 30% / 35% / 40% / 30% | s / s / s / 30% / 40% |
| 3 | 1-15 / 16-24 / 25-35 / 36-49 / 50-70 / 71-120 | 25% / 30% / 35% / 40% / 40% / 30% | 0% / 20% / 30% / 30% / 40% / 50% |

s = 20%, or 0% while calm and attacked at most twice (personality 1) or once (2). If threatened and not dominant: scientists 0.1%, soldiers 50% or 1% depending on its budget.

**6. Science** `0x506ef0`: `0x506e68` gives one science just enough scientists to finish next year. This is applied in order:

- sciences that can be finished very cheaply
- after year 20, sometimes the lowest science
- Military and Demographic if 2 levels behind Scientific while in danger, or 5 levels behind in general; Agrarian and Financial if 5 behind
- Scientific, until it leads by about 4-6 levels
- Urban when population is above 90-95% of the limit
- the weaker of Agrarian and Financial
- all remaining scientists by weighted random choice

**7. Targets.** The *main threat* is the neighbour with the highest (destroyed countries + 1) × relative strength / ((1 + attitude/100) × (1 + borders/20)). The *victim* is the first of these that finds one:

- before year 35, 30% chance: a neighbour attacked no more often than itself, favouring the least attacked
- if more than 20% of countries remain: the neighbour it likes least, with attitude below 10 × personality
- a neighbour smaller than half its size, preferring small ones
- a thinly populated neighbour (population / area below 1.4)
- the smallest neighbour, adjusted by attitude, anger and number of borders

*Borders* means its number of neighbours; for a country holding a map corner, half of that plus 1. `0x50188c`

**8. Soldiers**

| Situation | Deployment |
|---|---|
| Threatened, not dominant | all against the main threat. Personality 1 or 2 with H at least 1.3 × total wages: 90% against the victim, the rest against the main threat |
| Threatened and dominant | all against the victim. Personality 1 or 2 with soldiers' wages above H/2: 60% chance to split evenly with the main threat |
| Overshadowed only | at home until soldiers' wages pass H/(personality + 2), then against the main threat |
| Dominant only | at home until wages pass H/1.5 or soldiers pass half the area, or with 20% chance. Then personality 1: 70% against the victim; 2 and 3: 90% against the main threat |
| None | at home, unless crowded (over 1.5 per cell) or personality 3 with a large enough army: then against the victim |

**9. Assigning generals.** The army against the main threat gets the best attacker (`0x507980`). If the wages of that army are below H/6, it gets the most expendable general when threatened (`0x507ba8`), and is otherwise moved to the victim's border or home. The army against the victim must exceed area(victim)/20 + 1 and gets the fastest suitable general (`0x507a94`), as does home defence if its wages exceed H/(personality + 3), it is large compared with population growth, or the country has 6 or more generals. Remaining generals study while skill is below 30 or morale is at least 80 + Random(17) and skill below 100; otherwise they rest. An unassigned general aged 55 or more is dismissed if all places are taken, his speed + skill + morale is at most 200, and it is not after year 90.

### Reference results

40 games per row between computer players only, played by the original code. The port's results are in [engine.md](engine.md).

| Map, countries | AI | Median last year | Range | Wins by personality 1/2/3 |
|---|---|---|---|---|
| 50, 6 | Advanced | 84.5 | 73-106 | 12 / 17 / 11 |
| 50, 6 | Standard | 85 | 73-101 | 14 / 15 / 11 |
| 50, 12 | Advanced | 77 | 67-88 | 13 / 19 / 8 |
| 50, 12 | Standard | 77.5 | 66-95 | 9 / 14 / 17 |

## 10. Difficulty and score ●

Difficulty does **not** change the computer players or the rules.

| | Training | Normal | Expert |
|---|---|---|---|
| Map size | free | free | 100 only |
| Graphs of other countries during play | yes | no | no |
| Whole map during play `0x525817` | yes | no | no |
| Hall of Fame | no | yes | yes |
| Saves lower the score | – | no | yes |
| Automatic saving | yes | yes | no |

A new Expert game becomes Normal if a country starts with anything beyond the standard values. `0x5219fc`

**Score** `0x50eb34` = Round( ((countries + destroyed by you)² × (150 − year) + sum of your science levels) / (saves + 1) ). Only a win scores.

## 11. Options that affect rules

| Option | Default | Effect |
|---|---|---|
| `DeadAfterMove` | off in code, on in the supplied `general.ini` | Old generals die at the end of the year instead of when their turn comes (section 6) |
| `GivePopOnDestroy` | off | Winner gets the destroyed country's peasants |
| `AdvancedAI` | on | Purchase list in section 9 |

`Debug/ReduceCost` and the cheat check, which scrambles all countries when triggered (`0x51f358`), will not be ported.

## 12. Corrections to help and readme

| Topic | They say | The program |
|---|---|---|
| Prepared defence | 150% (help), 1.75 (readme 4.5e) | factor 2 |
| General's morale after attacking | 10, and 5 more at the border | 10 at home, 5 at the border |
| Lowest grade | not stated | 2; the price for grade 1 exists but cannot be used |
| New general's order | study (readme) | study for humans; computer players' generals start with rest |

## 13. Still open

- Sections marked ● have been read but not tested separately.
- Maps are generated by the same method, but not compared cell by cell with the original.
