# The settle search's "near an enemy's city" check never worked; what happens when it does (ticket 5810)

impl-5810, account B, 2026-12-19 EST. Source read at the x64 pin f3ecf56a4 and at upstream master 1301e9ec5. Scripts and
tables: `server/evidence/5810/`.

**Result `[L]` (60 seeds, 205 headless games): the check can be made to work in a few lines, but the AI then owns slightly fewer
cities, so by the rule frozen before the last arm the proposal is to leave the behaviour as it is and tell upstream that the
check does nothing.** At turn 150 a major owns 5.81 cities as the game is; 5.67 with the full fix (-0.138, 97.5 % interval -0.231
to -0.044); 5.73 when only cities of majors count (-0.079, -0.149 to -0.009). Both losses are smaller than the 0.25 set as
mattering. The full fix also loses fewer young cities (1.22 instead of 1.72 a game). A phony-war exemption changes nothing.
How firm this is: section 3.

## 1. The defect `[C]`

`CvPlayer::GetBestSettlePlot` (`CvPlayer.cpp`, pin lines 48404-48415, upstream 48300-48311) walks over all plots and skips
those that cannot take a city. One of its tests walks over the players we are at war with and, for a plot close to a city of one
of them, says `continue`. That `continue` belongs to the inner loop over the enemies, not to the loop over the plots: the next
enemy is looked at, and the plot is scored like any other. With AI logging on, the plot gets one "-2" line in the settle dump
per close enemy and then its ordinary line.

History (`git blame`, `git log -S` in upstream's repository) `[C]`:

| commit | date | what |
|---|---|---|
| c1960193a | 2015-06-17 | the check is written, already with its `continue` inside the loop over the players; major civilizations only |
| a3e07756f (02912e0d3) | 2015-07-27 | the loop runs over the cached list of wars; that list holds city-states, so they are meant from here on |
| f8622e78f | 2021-04-27 | a working check is added above it: plots of an enemy's tactical zone are skipped ("don't settle in enemy zones") |
| 86a057ec6 | 2021-11-01 | `IsCloseToBorder` becomes `IsCloseToCity`, `<` becomes `<=`: the range grows from 4 to 5 plots |
| e632da69d | 2024-06-09 | the braces round the dump line go; no change |

So it was never effective, in no version; it was not broken by a move.

**What `CvPlot::IsCloseToCity(player)` measures** (`CvPlot.cpp`, pin line 7247): the straight distance in plots to that player's
nearest city, at most `AI_DIPLO_PLOT_RANGE_FROM_CITY_HOME_FRONT` (5). No path, no landmass, no visibility: a city across a
strait or one never seen counts. Its other users are right: `IsBorderLand` (twice) and the "units near your cities" questions
of `CvDiplomacyAI`.

**The list of wars** (`UpdateCurrentAndFutureWars`) holds every living player we are at war with, city-states included,
barbarians not. City-states enter wars with majors all the time, through defensive pacts and as allies.

**Who uses the search** `[C]`: the city-founding operation (the target at its start and again each turn), the economic AI's
start of such operations, the homeland AI's loose settlers, a great merchant that can found a city, the weight of a settler in
a city's production, the "offshore expansion" strategy and the "somebody took my site" grudge. The question "is there any site
worth a settler" (`HaveGoodSettlePlot`, the strategy ENOUGH_EXPANSION) does NOT use it and knows no enemies: with the check in
force an AI can therefore go on training settlers for which the search then finds no site.

**What a human player sees** `[C]`: the settler's site recommendations (`Player:GetRecommendedFoundCityPlots`) are a search of
their own and do not change. Only the AI players' choices do.

**A settler already on its way** `[C]` (`CvAIOperationCivilianFoundCity::VerifyOrAdjustTarget`): the operation repeats the
search every turn. If its site has become barred it walks to the best other site; if none is left the operation ends
(AI_ABORT_NO_TARGET) and the settler becomes a loose unit of the homeland AI, which repeats the same search every turn.
A settler without a site then mostly waits: in seed 1 of the fix arm, unit 262219 of player 1 stood on (59,30) from turn 113 to
147 with no site for 31 of 32 searches (without the check there was one 4 plots away), until another player ended it `[L]`. That is read
from the test log and `stats.db`; the AI's own operation log was not switched on.

## 2. The A/B `[L]`

One x64 test DLL of the pin f3ecf56a4 with a switch, so every arm is the same binary: 0 as it is; 1 the fix; 2 the fix, but a
major's city in a phony war does not count; 3 the fix for cities of majors only. 60 seeds fixed in advance (30 Continents, 30
Pangaea), Standard, 8 majors, 16 city-states, Emperor, AI only, turns 0-200, AI logging off, VP 5.5.1, headless on the
workstation. Paired by seed; primary number: cities per major at turn 150.

Checks: the same seed played twice is identical in all of `stats.db` (arms 0, 1, 2 on seeds 1 and 2); arm 0 equals the
unchanged pin (seeds 1, 2); arm 1 equals a DLL with the clean change and no switch (seeds 1-4); every arm equals arm 0 up to
the first barred site (133 of 133 pairs, `diverge.tsv`). The exempt arm can differ from the fix only where a phony war alone bars a site: 9 of 60
seeds. It was played there and on seeds 1-4; elsewhere the fix's game stands for it (`played` = 0 in `games.tsv`).

| per game, mean of 60 | as it is | fix | majors only |
|---|---|---|---|
| cities per major, turn 100 | 4.35 | 4.26 | 4.32 |
| **cities per major, turn 150** | **5.81** | **5.67** | **5.73** |
| cities per major, turn 199 | 6.20 | 6.03 | 6.11 |
| cities founded within 5 of an enemy's city (city-states included) | 5.13 | 0 | 2.52 |
| other cities founded after the first | 35.6 | 39.3 | 37.4 |
| new cities lost within 30 turns | 1.72 | 1.22 | 1.35 |
| cities lost by majors, all | 7.3 | 6.5 | 7.9 |
| settlers ended by another player | 1.93 | 1.83 | 2.23 |
| settler-turns spent standing still | 474 | 498 | 485 |
| score at turn 200 | 1066 | 1059 | 1060 |

In the last four rows no difference is separable from chance; every number with its interval is in `analysis.txt`.

Why fewer cities: a city founded near an enemy major at war is lost within 30 turns in 13 % of the cases (24 of 184; 95 % 9 to 19),
other cities founded during a war in 5.5 % (43 of 779). So most of the barred cities would have stood those 30 turns, and only about three
quarters of them are founded elsewhere instead. At war the fix changes the best site in 29.5 % of the searches, 40 % of those
because of a hostile city-state alone.

## 3. How firm it is

- **The rule.** `server/evidence/5810/rule_5810.md` was frozen before the first game of arm 3, but after a look at seeds 1-20 of
  the fix. It calls a form harmful when the 97.5 % interval of its cities lies wholly below 0; both do, so it says: leave.
- **The design posted before any game was milder**: it refuted the fix only if cities fall WITHOUT fewer lost new cities or
  settlers. New cities lost did fall (-0.50 a game, 97.5 % -0.86 to -0.14), so by that wording the full fix is not refuted.
- **Both forms are also within the 0.25** that was set as mattering. It is a small, real cost, not a large one.
- **Seeds 21-60 alone** (not seen when the rule was written): the fix -0.122 (-0.234 to -0.010), still below 0; majors only -0.059
  (-0.147 to +0.028), open. The verdict on "majors only" hangs on a margin of 0.009 and on the first 20 seeds.
- Fix against majors only: +0.058 for majors only, 95 % -0.012 to +0.129: not separable.
- **Not tested**: a human at war with the AI (a human who declares early could keep the AI from settling within 5 plots of their
  cities), other speeds, sizes and difficulties, turns after 200, who wins.

## 4. A trap for whoever writes an exemption `[L]`

`CvDiplomacyAI::IsPhonyWar(player)` must not be asked about a city-state, and the war list holds city-states: the question ends in
`IsEndgameAggressiveTo`, whose precondition is a major (`CvDiplomacyAI.cpp` 3024 at the pin), and the game stops. The first two
test games died of it at about turn 49. Ask `isMajorCiv()` first.

## 5. The review package (nothing pushed or opened)

Texts: the ticket 5810, "Review package". Change: `server/evidence/5810/upstream-settle-near-enemy-city.patch`, the majors-only form
on upstream master 1301e9ec5 (local commit 71f48259c). `GetBestSettlePlot` is the same text at the pin and there `[C]`. The
changed file compiles without warnings with clang (debug and release flags) and Visual C++ 2008 `[L]`; no whole DLL was built
from upstream master, and this clean form was not played: arm 3 ran the same condition through the test switch.
