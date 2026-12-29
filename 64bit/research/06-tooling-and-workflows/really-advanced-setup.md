# Really Advanced Setup with Vox Populi (fork #115, ticket 5788)

2026-12-18. Read: the player's run logs, the mod's source (v15), VP 5.5 and 5.5.1 at their tags. Run live: three launches on
`c5h-551-a` (VP 5.5.1 in the mods form with EUI, EXE 26577625, the 0.1b9h1 installer for the patch-on arms, the 22-civ DLL).
Marks: `[C]` read in a file or log, `[L]` seen in the game, `[I]` inferred.

## 1. Result

**Not the patch.** Really Advanced Setup (RAS) and Vox Populi replace the same two game files. With VP's 43-civ part the setup
screen is dead, with the patch on and off alike, at the same line of VP's Lua [L]. Without it RAS's screen works under the
patch and starts the game, and VP's map script then stops on a function RAS's old copy lacks [L].

| File both replace | VP's copy | If VP's copy is used | If RAS's copy is used |
|---|---|---|---|
| `AdvancedSetup.lua` | `(3b) 43 Civs Community Patch` only | dead setup screen: Start Game does nothing [L] | RAS's screen works [L] |
| `MapmakerUtilities.lua` | `(1) Community Patch`, since 2026-06-15 | VP makes the map; RAS's own reading of start biases is gone [I] | no map and 0 living players [L] |

Fork #115's player has `(3b)` and RAS v15 active [C, `server.log`] and says Start Game does nothing: the first row. That it
is the same error on their machine is `[I]`: their `Lua.log` has not been read.

## 2. The live runs

`server/evidence/5788/drv_5788.sh`, 21:15-21:32 EST.

| Arm | Patch | Mods beside cp, vp, eui | Seen |
|---|---|---|---|
| 3 | on | RAS | RAS's screen complete; Start Game clicked, the load ran to its Continue button; `MapGenerator.lua:136: attempt to call global 'Plots' (a nil value)`; of players 0 to 62 none was alive |
| 1 | on | RAS, `(3b)` | `(3b) 43 Civs Community Patch\AdvancedSetup.lua:1275: attempt to index field 'EditButton' (a nil value)`; RAS's frame with empty panels; a click on Start Game lights the button and writes no line |
| 2 | off | RAS, `(3b)` | the same error at the same line |

Not run: the dead screen's Start Game click with the patch off (the error is the same, before any click), RAS without `(3b)`
with the patch off (upstream's reports cover it, section 4), and the way round it in section 6.

## 3. The dead screen

- RAS ships `AdvancedSetup.lua` and `AdvancedSetup.xml`; `(3b)` ships the Lua alone (the game's own file with two lines
  changed, [player-limits.md](../03-dll-engine-boundary/player-limits.md)). `(3b)`'s Lua then runs on RAS's layout, which has 2
  of the 36 controls it names. It stops at line 1275, before it gives `BackButton` (1333), `StartButton` (1344) and the
  Escape key their work [C].
- **Which copy wins: the mod with the newest row in the mods database**, not the one activated last. Here RAS was activated
  after `(3b)` and `(3b)` won; its row was 22, RAS's 21 [L]. An outside project (civ5-bazaar, issue 55) had reported the same
  rule. Print the rows with `python -I server/evidence/5788/mod_rows.py <cache/Civ5ModsDatabase.db>`. One order was run, not
  the reverse.
- **Why it can have worked before** (the player started a game on 0.1b7 with VP 5.5): not because of VP 5.5.1. The `(3b)` Lua
  is the same file in 5.5 and 5.5.1, and `MapGenerator.lua:136` calls `Plots` in both [C]. A VP without `(3b)` and with a newer
  row than RAS gives RAS's screen and VP's map functions, which is the one pairing that should work [I]. A reinstall, or
  adding the 43-civ part, changes the order.

## 4. The failed map

- RAS's `MapmakerUtilities.lua` (2015) lacks functions that VP's `AssignStartingPlots.lua` and `MapGenerator.lua` call, among
  them `Plots`, `Shuffle`, `Plot_GetPlotsInCircle`, `IsTropical`, `GetMinMatching` and `CivNeedsMountainStart` [C].
- Upstream has the same reports without this patch: #13140 (5.3.3: an error, then an instant defeat), #13333 (5.4.5: the
  `Zero possible players` check), #13338 (5.4.6: crash after the leader screen). Its answer (#13333): a known issue, RAS is
  currently not compatible.
- With the patch on there was no box and no crash in the two minutes watched: an empty map and the renderer's LOUD line
  `no revealed plot in the table after 10003 ms`, which is right for a map without players [L].
- In the modpack form a mod's file beats a package's
  ([upstream-lua-fixes.md](../03-dll-engine-boundary/upstream-lua-fixes.md) 7.4), so this fault is expected there too [I].

## 5. What the player's logs say, and what RAS asks of the patch

- Run 1 (0.1b9h1, proxy repo `8bc96ff34`, DLL pin `cd49e5a20`, the 43-civ DLL): healthy, 0 failed and 0 unimplemented calls,
  orderly end 197 s after the DLL loaded. `proxy-calls.tsv` has no `setVictory`, and `setCivilization` only the 63 calls of one
  player reset. RAS's Start Game handler calls both, `SetVictory` first, so it never ran [C]. Run 2 holds only `server.cfg`.
- RAS makes no `PreGame` call from its screen until Start Game. Its choices reach the game through its own user database, and
  its `LoadScreen.lua` applies them at the Dawn of Man screen; that code ran to its end with the patch on (0.40 s, no Lua
  error), on a map without players [L]. What it does on a good map under the patch is untested.
- Its city-state slider goes to 41, more than the 43-civ build's 20 slots [C].

## 6. For a player

- The sure way: play without Really Advanced Setup.
- **Untested**, from section 3: VP without its 43-civ part, installed after RAS. Or keep the 43-civ part, close the game and
  rename `(3b) 43 Civs Community Patch/AdvancedSetup.lua` and RAS's `LuaOverrides/MapmakerUtilities.lua` (add `.off`), with at
  most 20 city states. The second rename is reported to work on upstream #13338.

## 7. The driver

`bash server/evidence/5788/drv_5788.sh <inst> keep | ras in | install | screen TAG "cp,vp,eui,Really Advanced Setup" | press TAG
| stop | m43 in | order | collect TAG | remove | m43 out | ras out | back`, with the pool claim and a desk slot; `W5788` holds RAS
under `in/ras15` and the installer. The Lua channel is silent in the front end, so the patched main menu opens the screen
(`open_setup.lua`, spec `setup=advanced`) and `Lua.log` gives the verdict. About 2.5 min to the screen.

- TRAP `[L]`: on a game without living players `stop` waits for a human turn behind the load screen. Close it with
  `frontend.py -i <inst> dismiss`; the stop then ended the game within 20 s.
- TRAP `[L]`: a new game moves the copy's autosaves into `auto/prev`; take a snapshot first when another ticket needs them.

Source read: RAS v15, civfanatics.com resource 20830 (2016-10-05), archive SHA-256
`ce711071eaa37bb25cbf161c2e3146ae0ce3e8fbf6e66974aa83031dbde05bee`; no licence stated, so nothing of it is in git.
