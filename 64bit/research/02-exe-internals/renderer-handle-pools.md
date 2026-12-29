# The EXE's renderer handle pools and what happens when one is full (tickets 5857, 5872, 5881)

impl-5827, 2026-12-20; sections 5 and 6 impl-5872, 2026-12-20. EXE build 4390913, ImageBase 0x400000. `[C]` = read in the EXE's code (`dumpbin /disasm` on the local copy; no listing is committed),
`[L]` = live, `[I]` = inferred. The tables behind the handles: `../05-graphics-composition/water-system.md` 9.1. The bug a player sees:
`../05-graphics-composition/city-renderer.md` 13.15 to 13.15.3, K89.

## 1. The four pools [C]

| Pool | Address | Limit | Allocator | Makers |
|---|---|---|---|---|
| draw records (0x80 bytes each at 0x313DE88) | 0x30BCE00 | 131,072 | 0x8C5C00 | 0x8C69B0, copy 0x8C69F0 |
| vertex buffers | 0x3014280 | 6,144 | 0x8C5B50 | 0x8C6140 (data), 0x8C61E0 (dynamic) |
| index buffers | 0x3068840 | 6,144 | 0x8C5B50 | 0x8C62F0 (data), 0x8C63A0 (dynamic), 0x8C6280 (description only, no D3D buffer yet) |
| textures | 0x413E2C0 | 12,288 | 0x8C5CB0 | [terrain-detail-0-interface-icons.md](terrain-detail-0-interface-icons.md) |

Each pool: +0 spin lock, +0x40 the next number never used, from +0x44 one use count per number, then a list of numbers given back. Number 0 is never given
out: it means "none", and the releases (0x4C5F60 for the two buffer pools, 0x8C4040 for a record) do nothing for it. 6,142 handles can be live in a buffer pool.

## 2. What a full buffer pool does [C]

1. The allocator 0x8C5B50 finds no number given back and `next + 1` at the limit (test 0x8C5BDA): it returns 0 (0x8C5BE1). No message, no use counted.
2. The makers do not test for 0. They write size and format into description 0 (0x3020840, 0x3074E00), let D3D create the buffer into pointer entry 0
   (0x301A708, 0x306ECC8) and return 0. The pointer that stood there is overwritten without a Release, so one D3D buffer a refusal stays behind [I].
3. The draw 0x8BF5B0 takes the index handle (record +4) and the vertex handle (record +8) and binds the pointers of those entries (0x8BF861, 0x8BFBBD). No test for 0.

So every mesh made after the pool is full has handle 0 and draws with the buffers of the LAST refused mesh, but with its own index count. D3D reads past the end as 0, so
the game does not crash: it draws a wrong or torn mesh. A full draw-record pool works the same way with record 0.

## 3. What fills the two buffer pools over reloads: the city walls

**The EXE does not give the walls' buffers back at the end of a game** [C, L]. It is the game's own fault; VP64 neither makes it nor makes it worse.

- For each city with walls the baker 0x75A220 makes one draw record, one vertex buffer and one index buffer (0x75A49B, 0x75A4B7, 0x75A4DA) and keeps the numbers in the city's
  draw object at +0x4AC, +0x4B0 and +0x4B4. The objects (0x4F0 bytes) are the list at +0x1F9B4 of the city draw system 0xCD0D98, its count at +0x1F9B8 [C].
- The three numbers are given back in two places, both at a rebuild of a LIVE city's walls: 0x51FEE0 (one direct caller, 0x7387BB) and the baker's own start [C].
- The end of a game, 0x580C50, first removes each city (0x580EB5: 0x5246A0, 0x4BD1D0, then 0x5320D0 for each: 0x6D4AA0, and the slot is marked free) and then clears the list
  (0x580EBF: 0x6AF230, with 0x6268E0 and the destructor 0x7796B0). Neither step gives the numbers back [C]. A razed city goes through the same 0x5320D0 and loses its set too (6.6).
  *Corrected 2026-12-20 (impl-5872): this said that 0x6AF230 alone does the end.*
- The search: every instruction of the code section with a displacement of 0x4AC, 0x4B0 or 0x4B4. The other hits in this object set the fields to 0, copy them when the list moves
  (0x75549E) or write them into the record; the rest belong to other structures. A release through a computed pointer would not show in it.

**Measured** (oldpc, fork #114's save, turn 645, 180 x 94, 259 cities, **246 with walls**, counted in the running game by the buildings' `CityWall`; `server/evidence/5857/loads.txt`,
`server/evidence/5872/`) [L, 2026-12-20]. Live handles at rest:

| | vertex | index | per load | draw records | per load |
|---|---|---|---|---|---|
| without VP64, loads 1 to 5 | 2,634 to 3,618 | 2,625 to 3,609 | **+246 each, every load** | 54,952 to 71,889 | about +4,230 |
| VP64, `PackTerrain` 0, loads 6 to 15 | 3,826 to 6,040 | 3,839 to 6,053 | **+246 each, every load** | 52,515 to 55,818 | +367 |
| VP64, load 16 | 6,142 | 6,142 | full | 56,187 | |
| **VP64 with the mend of section 5**, loads 2 to 18 | 2,597 to 2,613 | 2,610 to 2,626 | **+1 each** | 50,804 to 52,756 | about +122 |
| the same session, key set to 0, loads 19 and 20 | 2,859, 3,105 | 2,872, 3,118 | +246 each | 53,124, 53,490 | +367 |

- The two predictions (VP64 full in load 16 with the misfit draws starting there; the game without VP64 also +246) were written down before each run and held.
- By material: 245 of the 246 a load hang on material 5 (the number the baker passes): these are the walls. 1 hangs on material 3 and **is no wall** (next point but one). The 246 walled cities that Lua counts against 245 sets: one
  city has no set; which is not known.
- The terrain's records (material 73, TerrainShader) also stay without VP64: about 4,000 a load. That pool would be full at about load 19 [I], after the buffer pools. With VP64, whose
  server draws the terrain, 367 records a load stay: **245 for the walls, 120 of material 73, one of material 93 and one of material 3** [L, 2026-12-20, 16 loads, `left5872.py`, `live-20261220-1.txt`].
  *Corrected 2026-12-20: this said 246 for the walls and "the other 121 are open". Who makes the 120 records of material 73 under VP64 is still not known; 131,072 records last for about 220 loads with the mend.*
- **The one small pair a load (ticket 5881)** [L, 2026-12-20]. One draw record of material 3 with a vertex buffer of 4,480 to 5,600 bytes and an index buffer of 1,488 to 1,824 bytes, about 7 KB, each held once, stays from every
  load. It is the LAST pair made in the load (after the walls). The game without VP64 has it too: job 20261220-085720-3987, vertex buffers 2634 (5,040 bytes), 2880 (4,480), 3126 (5,600), 3372 (5,040) in loads 1 to 4. With VP64 and the mend:
  from load 1 on; in loads 2 to 17 ten times 5,040 / 1,656 bytes and six times 5,600 / 1,824, in no order. So **the size does not follow the map, the units or the features: the save is the same in every load**. It is one of about 91
  meshes of that kind (3,360 to 7,280 bytes, in steps of 560 and 168), whose sizes change from load to load. **They are the bridge decks, and the scene end's clear of their pool misses the last one: section 7 (ticket 5881, 2026-12-21).**
  *Corrected 2026-12-21 (impl-5881): this said "which object they are is not known; our reading of the bridges' meshes (60 bytes a vertex) does not fit".* The record of material 93 names
  vertex buffer 1 and index buffer 1 (128 and 24 bytes: one rectangle [I]) without raising their use count, so it costs a record and no buffer.
- **Each wall set that stays is held exactly once** (record, vertex, index: 1, 1, 1): after loads 1, 3 and 5 without VP64 245, 735 and 1,225 sets of material 5, and one a load of material 3 (`holders.txt`, `holders5872.py`)
  [L, 2026-12-20]. The other records of these two materials share their buffers (5 to 215 holders) and do not grow. So the mend's test for exactly one holder (6.4, step 3) fits the real walls.
- Textures do not grow.

**How many loads a session holds:** (6,142 - live handles after the first load) / cities with walls, in whole loads after the first. Here 3,508 / 246 = 14.3 (without VP64), so load 16
fails. With 50 walled cities it is about 70 loads. Small and early games never reach it. A restart of the game empties the pools.

## 4. Who else asks for buffers: what can look wrong once a pool is full

Callers of the five makers (78 call sites, `dumpbin`, direct calls) [C for the addresses; the system by the knowledge base, [I] where marked]:

| Made at | System (function) | Reached by a full pool |
|---|---|---|
| each load or in play | polar ice 0x4956F0; river 0x6B1580; coast waves 0x6A6490; improvements, resources and landmarks 0x7B2150; city walls 0x75A220; terrain 0x678290 | yes: the ones made after the pool is full |
| when needed, kept after | water sprites 0x739DC0; particle effects 0x8FA730 [I] | when they grow |
| at the program's start | city and wonder models 0x43A930, 0x6E0A80; forest and fog 0x44A570, 0x68F470, 0x5BB6E0; trees 0x6C1CD0; arrows 0x526850; minimap 0x54E670; highlights 0x600950, 0x523EE0; overlays 0x45CCC0, 0x56FE80, 0x4F84F0, 0x7227E0; the interface 0x5C97B0 | no, they hold their handles already; a second start in the same process (a mod change) is not checked |
| not identified | 0x406830 (from 0x487680), 0x415BA0, 0x84D890, 0x80E580 (strategic view [I]) and 11 others | not known |

Seen so far: bridges and walls only, because only those two are read by our tap. A player's report that fits: a session of many loads of a late game, then torn or exchanged meshes of
walls, bridges, improvements, resources, rivers or ice, gone after a restart.

## 5. State of the mend

**Built 2026-12-20 on branch `task-5872-wall-buffers`, design A of section 6 with the guard; run in the game the same day, with the result below.** The MC agreed to the design the same day. *This section said "design proposed, no product code" until then; the
first sketch (note the numbers before 0x6AF230, give them back 30 submitted frames later) fell with section 6: 0x6AF230 is too late, the cities are gone by then, and no wait is needed.*

| Part | File |
|---|---|
| the mend, its refusals, its line in the log | `proxy/src/proxy_wall_release.cpp`, `.h` |
| the hook on `setGameStarted`: the key, the mend, the guard, then the call goes on | `proxy/src/proxy_wall_release_hook.cpp` |
| the guard: the two pools at 90 % | `proxy/src/proxy_pool_guard.cpp`, `.h`, in the frame-hook chain of `proxy_ui_bridge_rt.cpp` |
| the return address for this one hook | `proxy/gen/gen_runtime.py`, `RETURN_ADDRESS_HOOKS` |
| the key | `[Extras] FixWallBuffers` (id 66), **1 in the table since 2026-12-21** (the owner's D432, ticket 5899; it was 0 until the owner decided), under `EnableBugfixes = 1` as every bugfix, taken at the next load ([options-file.md](../07-architecture-decisions/options-file.md)) |
| addresses for both EXE builds | `exebuild/symbols/proxy.tsv`, names `wr_*` |
| unit test, live job | `proxy/tests/wall_release/`, `server/evidence/5872/` |

In `vpproxy.log`, once at each end of a game with the key on: `wall buffers: end of a game: N cities, the wall buffers of M given back; in use before: V vertex and I index buffers of 6142 (ticket 5872)`. When something is odd:
`wall buffers: LOUD: ...`, and the part is off until the game is started again. The guard has no key: `buffer pools: LOUD: ...`, once, at 5,530 live numbers in either pool.

**Live, 2026-12-20** [L] (`server/evidence/5872/live-20261220-1.txt`; oldpc, EXE 4390913, VP 5.5.1 43-civ over 0.1b9h1, the save of section 3, job 20261220-122600-742b, 70 min, one session of 21 loads):

- At each of 17 loads from the running game the mend gave back 245 sets. **The walls' own count was 245 after each of the 18 loads: it grows by 0.** Both pools grew by 1 a load (the small pair of section 3), where they grew by 246 and were full in load 16.
  No LOUD line of the mend or the guard, no draw left out, no full pool. The EXE's free address space after load 1 was 1,521 MB, after load 18 1,180 MB: something else of the EXE's or ours still grows over reloads, and it is not the handles.
- **The failing side in the same session:** the key set to 0 in the running game: +246 in both of the next two loads, no line of the mend. The key back to 1: the next end gave back 245 again, and the pools grew by 1.
- A return to the main menu, then the same save: 245 given back, +1.
- The ticket asked for "load 18 within 10 of load 2"; it was +16, so the judge script says NOT PASSED. The MC decided (#53428) to judge by the walls' own count; the small pair is ticket 5881. The script's limit was not changed.
- The running game was ended and freed 19 times in this way while VP64 drew, with no fault. That is the evidence for 6.3's last point; it is not a proof for every machine.
- Not shown by this job: another map after the save. The second save had been made without two of the first one's mods, and the server refused it on purpose (save-mod-mismatch, exit 2).

**Live, second job, 2026-12-20** [L] (`server/evidence/5872/live-20261220-2.txt`; job 20261220-161242-616e, 16 min, the same set and save): **another map between two loads of the save.** The save, the main
menu, a new game (Continents small, 66 x 42), 3 AI turns, the main menu, the save, the main menu, a new game (Pangaea tiny, 56 x 36), 3 AI turns, the save from the running game.
- Live vertex / index handles at the save's three rests: 2,596 / 2,609, 2,597 / 2,610, 2,598 / 2,611: +1 a load, as with the same save over and over. In the new games 1,893 / 1,878 and 1,766 / 1,747.
- The mend's lines: 245 at each end of the save's game (three, the last at the job's exit), 0 at the end of each new game (18 and 12 cities, no walls by turn 3). No LOUD line of the mend or the guard, no draw left out, no full pool, exit 0.
- Not the mend's: at each load of a SMALLER new map after the big one, two `farmfields: ... not joined` lines and one `ice GRID MISMATCH` (the ice grid of the new map, the request's map still 180 x 94); see
  [server-host.md](../03-dll-engine-boundary/server-host.md) 22.7. The judge script counts them, so its verdict stays NOT PASSED by its own LOUD rule.

**Offline, 2026-12-20** (`server/evidence/5872/gap-20261220.txt`): `test_wall_release` 94 of 94: without the mend the model's pools run out in game 19, with it 40 games leave the same numbers in use; each refusal of 6.4, both EXE builds,
26 planted faults found, ASan green. 400 walled cities take 0.04 to 0.07 ms with a stand-in for the EXE's release [C]. The generated files differ only in the one hook's declaration and its call.

With the key at 0 the hook reads the options and passes the call on; no function of the mend is entered. The guard's reads are the only other thing that is new then.

**Default on, 2026-12-21** [C] (ticket 5899, the owner's D432 "yes, ship FixWallBuffers on by default"): the table's default is 1 (`options/src/vp64_options.cpp`, `kApprovedDefaults` in
`options/tests/test_options.cpp`), so a `VP64Options.ini` without the key, or with it only on a `;` line as the default file writes it, has the mend on; a file
that says `FixWallBuffers = 0` keeps 0, and `EnableBugfixes = 0` still turns it off. No release had the key before (0.1b9h3 does not; its notes call the
wrong walls not fixed yet), so the first release with the mend ships it on. The installer's page starts the box ticked unless the player's file or the
release's option set says 0 (`OptLoad` in `tools/installer/patch64.iss`; the installer writes a key only when it differs from the default or the file already
sets it). The offline test now runs the mend by the key's default too (`WithTheMend(build, "", ...)`) and keeps the key at 0 for the guard's cases.

## 6. The mend: hook point and design (impl-5872, 2026-12-20)

Read by the headless Ghidra route, with a raw search of the code section for calls where Ghidra had none. Written before the first run in the game: [C] or [I] unless marked. What the game showed later is in section 5.

### 6.1 Recommendation

At the end of a game, inside the DLL call the EXE makes before it takes the cities down, the proxy calls the EXE's own "take this city's walls away" (0x51FEE0) for each city that still holds wall
buffers. It is the function the EXE runs before every rebuild of a wall. We write nothing to the EXE; its function gives the three numbers back and sets the three fields to 0.

### 6.2 The hook point [C]

`ICvPreGame1::setGameStarted(false)` (slot 132, +0x210), called at **0x580CF0** (return address 0x580CF2) near the start of the scene's end 0x580C50. It runs before the cities are removed (0x580EB5)
and the list is cleared (0x580EBF), with no way round it. It is a method of the DLL, so the call lands in the proxy already: no EXE byte, import or vtable is touched.

**The argument alone is not enough.** The EXE passes false at two sites:

| Site | What it is | Argument |
|---|---|---|
| 0x580CF0 in 0x580C50 | the end of the scene | false: **the mend's site** |
| 0x78E62F in 0x78E0A0 | hosting a game from a save's header | false: **must be left alone** |
| 0x49632A, 0x50AE4F, 0x548E5B | start of a game, multiplayer resync | true |

Quick load (0x5FD190, 0x659AC0, 0x78E0A0) reaches the second site without a scene end before it, so the old game may still be drawn then [I]; giving its walls back there would take them off the
screen. So the hook compares its **return address** with 0x580CF2, as `proxy_pacing.cpp` does for another method. A hand-written `ProxyHook_...` is called by the generated method and
sees the proxy's own return address: `proxy/gen/gen_runtime.py` has to hand the generated method's return address to this one hook (a few lines; the only change outside the new files).

Who runs 0x580C50. It does nothing when no scene is up (the byte +0x1C0 of the view) and clears that byte at its end, so a second call is empty [C].

| Way | Caller | Passes the hook |
|---|---|---|
| load a save from the running game | 0x43D030, before it hosts the new one | yes |
| return to the main menu | 0x6E3230 [I on the name] | yes |
| restart with the same settings | 0x774950 [I on the name] | yes |
| multiplayer resync | 0x50AE10 | yes |
| view change, load states 10 and 11 | 0x705940, 0x7B15E0 | yes |
| not named, three alike, each an end of scene and then the release of some objects | 0x46BAB2, 0x6C4633, 0x6F7723 | yes |
| quick load | by one of the above, later; which one is not followed [I] | yes [I] |
| program exit | 0x77E5E4 | yes (and does not matter) |
| a load that fails | nothing if no scene is up; then there are no cities | - |
| mod change | none: it happens in the menus, after the main menu way; the list is empty | - |

0x6AF230 has two callers in all: 0x580EBF, and 0x56F2A3 at the program's exit, after 0x580C50 [C]. Thread: the EXE's main thread (`setGameStarted(false)` was seen on the "ui" thread in stored
runs [L, engine-contract.md section 8]); the design checks the thread id and refuses another.

### 6.3 What the EXE's release does [C]

- **0x51FEE0**: thiscall, ECX = the city draw system 0xCD0D98, first argument = the ADDRESS of a slot index, a second argument it does not use, the callee clears the stack (8 bytes). It checks index
  against count and that the slot is live (bit 31 of +0x4B8 clear), clears the city's wall piece bytes, gives back index buffer, vertex buffer and record, and sets the three fields to 0.
- **0x4C5F60** (buffers; pool in ECX, the number on the stack) and **0x8C4040** (records; sets its pool itself): under the pool's own spin lock the use count goes down by one; at 0 the number goes into
  one of four waiting lists. Number 0 does nothing. **There is no test for a count that is already 0**: a second release of one number would spoil the pool.
- **The D3D buffer is not released in the call.** The renderer's end of a frame (0x8C5A70) empties the oldest of the four lists: D3D Release, pointer entry to 0, number free again, three to four
  submitted frames later. At the very end of 0x580C50 (0x581319) 0x8C5B30 empties all four at once.
- **The EXE does exactly this for its other systems** in the same 0x580C50: the river's two buffers (0x6A1C20) and the DynamicGeometry pool of the bridge decks and border rings (0x441A90, section 7) are given back there by the same functions, on the same
  thread, and go out by the same 0x581319. The walls are the one that was forgotten. *Corrected 2026-12-21 (impl-5881): 0x441A90 was called "the terrain's list"; it also misses up to one slot per free hole, section 7.3.*

So the 30 frames of ticket 5791 are not needed: the waiting lists are the EXE's own answer to "a job may still hold it". Whether frames are drawn during a load does not matter either. What is
left [I]: the renderer can submit in a job (0x8C6D30) or at once (0x8C6B40), by the byte +0x33F7D; its start sets 1. In the job form the last frame's job could still run when 0x581319 empties the
lists. The EXE takes that risk for its own buffers at that place; the mend adds entries to the lists, not a new kind of risk. *Live 2026-12-20: 19 ends of a game with 245 sets each, no fault and no draw left out [L].*

### 6.4 Design A (recommended)

(Built under the names of section 5.) A new file pair beside `proxy_drawlists`, called from `ProxyHook_ICvPreGame2_setGameStarted`, before the call is passed to the server:

1. Value false, return address = the table's 0x580CF2, main thread, build table complete. Else: nothing, only pass on.
2. Read list and count. Count above 4,096 or a null list with a count: refuse.
3. First pass, reads only: for each live slot with a non-zero number: number inside its pool's limit, use count exactly 1, D3D pointer entry not null, and no number seen twice in the list.
4. Anything odd: nothing at all is given back, the part is off for the process, one LOUD line that names the slot and the value.
5. Second pass: 0x51FEE0 for each of those slots; the three fields must read 0 after it, else stop and refuse as in 4.
6. One log line: cities, sets given back, live vertex and index handles before.

Cost: one pass over about 260 slots and about 740 locked decrements, once at each end of a game: well under a millisecond [I].

**Against a double release:**

| Who could release the same number again | Why it cannot |
|---|---|
| the mend, a second time | the fields are 0 after the first; 0x580C50 does not run twice for one scene |
| the rebuild of a wall (0x7387BB, then the baker 0x75A220) | same thread, so not during the mend; after it the fields are 0, and number 0 does nothing |
| the city's removal and the list's end that follow | they never read the three fields (that is the bug) |
| a later EXE that mends it itself | its bytes differ: the pattern of the end or of 0x51FEE0 fails and the part is off; if it did the release before us, the fields are 0 |
| a number that is already free or given to another mesh | nothing is kept between games, the numbers are read and used in one call; step 3 wants use count 1 and a live pointer |

The server's copies go by content and are overwritten at every buffer creation (`ResPut` in `shell/composite/unit_filter.cpp`, city-renderer.md 13.15.3) [C]. D3D will use addresses again more often than today;
that path is the one this covers.

### 6.5 The alternatives

- **B, note now and give back 30 submitted frames later** (the first sketch): not recommended. The notes must outlive the list; the DLL is unloaded at a mod change and they are lost; the new
  load asks for handles while the old ones are still held (a nearly full pool fails although room was coming); and after the wait a number may belong to another mesh, so use count and pointer would
  have to be compared. It buys safety against a running job, which the EXE's waiting lists give already.
- **C, as A but with 0x4C5F60 and 0x8C4040 called directly and the three fields set to 0 by us**: works for slots marked free too (razed cities), but it writes into the EXE's data and repeats what
  0x51FEE0 does. Only if razed cities ever matter.
- **D, the guard alone** (6.7): says what happens, mends nothing.

### 6.6 What design A does not cover

- **A city razed in play** [C]: its removal (0x6EF28C, 0x5320D0) drops the three numbers the same way; they stay readable in the free slot until a new city takes the slot (last freed, first used) and its start
  sets them to 0. 0x51FEE0 refuses a free slot. One set for each razed walled city, against one for every walled city at each load: hundreds of razings in one session before it shows.
- **A captured city**: the create event finds the live slot at that hex and keeps it, so nothing should be lost [I].
- The draw records of the terrain's shader (120 a load with VP64, about 4,000 without), one record of material 93, and the one small pair on material 3: it is no wall and stays at +1 a load (section 3). Far from the limits.
  The pair is a bridge deck that the DynamicGeometry pool's clear 0x441A90 misses; the same hook can give it back (section 7.4, ticket 5881).
- EXE runs without our proxy.

### 6.7 The guard

One LOUD line when a buffer pool has 5,530 (90 %) live handles or more: counted at the end of a game by the mend, and once some seconds after a load in the frame-hook chain beside `ProxyDrawLists::FrameHook`. Reads only:
the use counts of two pools, 12,288 words, tens of microseconds [I]. It needs the two pool addresses and the limit site 0x8C5BDA and nothing else of the mend, so it can ship alone. Recommended: together with
A, as the check that A works; alone only if A is refused.

### 6.8 Builds, tests, effort

**Both EXE builds** [C]: the 14 code and 6 data addresses of this section were carried to build 26577625 by `tools/exebuild/addr_match.py`, all "high"; the 11 functions 0x51FEE0, 0x4C5F60, 0x8C4040, 0x580C50 (whole),
0x6AF230, 0x5320D0, 0x75A220, 0x738780, 0x8C5B30, 0x6D4AA0 and 0x41C1B0 are equal there but for their address operands, and the operands checked lead to the carried addresses. That build's addresses are not
in this repository (D218).

For the build table (`exebuild/symbols/proxy.tsv`; `dl_city_system` is there already): the release 0x51FEE0 and its caller site in 0x738780 (the system in ECX, the index by address), 0x4C5F60, 0x8C4040, the
scene end's call 0x580CE5 to 0x580CF2 (slot +0x210, argument 0), the order site 0x580EB0 to 0x580EBF (the cities go after the call), the pools 0x3014280, 0x3068840, 0x30BCE00, the pointer tables 0x301A708 and
0x306ECC8, the limit site 0x8C5BDA. The pattern over 0x51FEE0 fixes the list, count, object size, free bit and the three field offsets. The new header goes into
`exebuild/patterns.txt`. No match or an unknown build: the part is off with one log line. *As built, the option key turns it off; there is no environment variable.*

**Unit test** `proxy/tests/wall_release` (after `proxy/tests/drawlists`): a made-up image with a city list, two buffer pools and a record pool that refuse at their limit as the EXE's do, and stand-ins for the EXE's
functions. Failing first: 16 ends of a game with 246 walled cities WITHOUT the mend must run into number 0; with it the live count is the same after each. Then: a second end; a live slot without
walls; a free slot that still holds numbers (left alone); use count 0 and 2, a number past the limit, a null pointer, one number in two slots (each: nothing given back, off, one line); the hosting site's
return address; the value true; another thread; one changed byte in each pattern. It proves the logic and the refusals. It does not prove the EXE's drain or the picture.

**Live** (the plan; what came out is in section 5): `server/evidence/5872/job5872.py`: arm v of `job5827.py` with 17 reloads on oldpc, then, driven by the script, one picture of a walled
city, two loads with the key set to 0 in the running game (the failing side), the key back to 1, the main menu with the same save, the main menu with a save of another map, and the first save again: 23 loads, about 85 min, and the judge of acceptance 2 and 4. A picture WITHOUT the mend after load 17 needs a second arm of about 60 min; since the pools without the mend are on record
(section 3), one picture with the mend and "no draw left out" say the same for less.

**Effort for part 2**: about 3 h of code and unit tests, one proxy build in both variants, 75 min of oldpc for one arm and the menu way (135 with the picture pair).

### 6.9 Not known

- *(Until 2026-12-20 this said "no live proof of any part". Seen live since: the hook point at a load from the running game and at a return to the main menu, the mend, the key. Not seen: the other rows of 6.2's table, the two refusals in the
  game, build 26577625.)*
- The overlap of the last frame's job with the drain at 0x581319 (6.3), and which of the two submission forms runs in our product.
- Whether the old game is still drawn at quick load's hosting (6.2): the return address makes the answer unimportant.
- Between 0x580CF0 and 0x580EB5 no call that draws or rebuilds walls was seen in 0x580C50 itself; its callees on that stretch were not all followed [I]. A rebuild there would lose that one city's new set, no more.

## 7. The one small pair a load: a bridge deck that the DynamicGeometry pool's clear misses (ticket 5881)

impl-5881, 2026-12-21. Read in the EXE's code (headless Ghidra, decompile and listing of build 4390913, read only; nothing of it committed) and in 5872's existing dumps; no new run in the game.
Dumps: arm s (without VP64) of job 20261220-085720-3987 and the VP64 arm with the mend of job 20261220-122600-742b, both oldpc, the save of section 3. Reader:
`server/evidence/5881/pair5881.py` (`run5881.sh`), output `server/evidence/5881/pairs-20261221.txt`.

### 7.1 Which object: an ancient-style bridge deck [C, L]

- The pair is a **road or rail bridge deck over a river**, the ancient pieces of `Bridges.gr2` built by the EXE per crossing (landmark-renderer.md 8.1 and 8.2): End2 + k x Mid + End1 of the
  ANC set, so 168 + 28k vertices of 20 bytes (the half-float form) and 288 + 42k R32 indices. The three leaked sizes of arm s fit exactly: 4,480 / 1,488 bytes is k = 2 (224 vertices, 372 indices),
  5,040 / 1,656 is k = 3, 5,600 / 1,824 is k = 4 [C: piece sizes from the file, 4877; L: buffer sizes from the dumps]. The same holds for every leaked pair of the VP64 arm (loads 2 to 5: k = 3, 3, 4, 3).
- **The family of section 3 is the decks:** of the material-3 records held once in load 3 of arm s, 93 fit ANC exactly (k = 0 to 6) and 8 do not: seven small meshes of the 32-byte format with R16 indices,
  and one mesh of 1.5 MB (1,508,880 / 504,876 bytes; textures 10224, 10225) [L]. 93 = 91 decks of that load + the 2 left by loads 1 and 2; in load 10 of the VP64 arm 100 = 91 + 9 [L].
  All decks name the textures 10206, 10207, 659, 628, ... (ten slots). *The earlier "our reading of the bridges' meshes (60 bytes a vertex) does not fit" (section 3) compared the file's 60-byte vertices; the EXE's copy is 20 bytes.*
- **Why the size changes from load to load:** the deck is bent along the crossing's route curve, which the EXE draws at random at each load (extras.md, the bridge chain, step 7), so the number of Mid pieces of
  one crossing can differ between loads; which crossing is laid last can differ too [I].
- **Why it is the last pair made:** the EXE lays the decks one plot per frame after a load (`0x5AB0C0`, called by the per-frame function 0x6FBA80 under system bit 2) [C], after the cities and their walls.

### 7.2 Where the decks live: the DynamicGeometry instance pool [C]

| Part | Address | What it does |
|---|---|---|
| the system | 0xC8F908 (DynamicGeometryVisSystem, landmarks-and-models.md) | +0x150 head of the free list (0x0FFFFFFF: none), +0x154 **live slots**, +0x158 the slot array (0x80 bytes a slot), +0x15C **slots used** (the high-water mark) |
| a slot | +0x0 byte: 1 = free; +0x4 next free; **+0xC draw record, +0x10 vertex buffer, +0x14 index buffer** | |
| get a slot | 0x7A65D0 (on the fields from +0x150; ECX by their use, I) | a free slot first, else slot number = slots used, then used + 1; live + 1 |
| give one back | 0x628FE0 (thiscall, ECX = 0xC8F908, the address of a dword holding the slot number) | if number < used and the slot is not free: releases index buffer, vertex buffer, record (0x4C5F60, 0x8C4040), sets the three to 0, marks the slot free, live - 1, puts it on the free list, writes -1 into the caller's dword. Used is not lowered |
| users | only two, by the callers of 0x7A65D0 and 0x628FE0 | **bridge decks**: 0x5AB0C0 takes one queued plot, gives back the plot entry's three slots (+0, +4, +8: one per edge it owns), then lays a deck for each edge with 0x604FD0 (0x7A65D0, then the maker 0x7B2150 into the slot). **Border rings**: 0x5BF9A0 (per frame) -> 0x5321E0 gives the ring's slot back and lays it again (0x676AE0 -> 0x7A65D0); 0x5707C0 removes one; 0x420380 removes the whole list |

The rings are lists of 0x20-byte entries, the slot number at +0x1C, keyed by a hex; 0x5321E0 walks a border (six directions, at most 200 steps). That they are the Great Wall's ring is [I], from
city-renderer.md (the Great Wall ring is a CPU-built material-3 mesh along the empire's border, 2026-11-19) and from the dumps: the one 1.5 MB material-3 mesh of this save is the only one held once that is not a deck.

### 7.3 Why one slot a load is lost [C]

The end of the scene 0x580C50 does, in this order (each under its system bit of 0xCC8E74 + 0x940):

1. bit 0x20, the cities: **0x5246A0 -> 0x420380 gives back every ring slot** through 0x628FE0. Each one lowers the live count; the slots used stay.
2. bit 2, the landmarks: ... 0x52C350, then **0x441A90 with ECX = 0xC8F908** (call at 0x580F84).

**0x441A90 runs its loop for slot numbers below the LIVE count (+0x154), not below the slots used (+0x15C).** For each slot in that range that is not free it gives back vertex buffer, index buffer and record; then it sets
free head 0x0FFFFFFF, used 0 and live 0. So every slot that is still live and has a number at or above the live count keeps its three numbers, and once the pool is cleared nothing names them any more.
With h free slots below the top at that moment, the last h live slots are lost.

At step 2 the free slots are the rings given back in step 1 (and any slot freed in play and not taken again). This save has one ring, made while the cities load, so its slot is low; the decks come after it, so the
highest slot is the last deck laid. **One ring released -> one hole -> the last deck is lost: one material-3 record and its two buffers a load**, with and without VP64, as measured at every load of section 3
(arm s loads 1 to 4, the VP64 arm with the mend loads 1 to 17) [L for the count; the hole being the ring is C for the order of the calls and I for this save's slot numbers, which the dumps do not hold].
The 245 wall sets of section 3 are another bug in the same function (the walls are never given back at all); this one is a wrong bound.

*Prediction, not yet seen in the game [I]:* a game with no ring loses no deck at a load from a rest; a game whose rings are made after its decks, or one with more holes (rings removed or decks re-laid in play
without a new slot), loses as many decks as there are free slots below the last live ones. Bridges removed in play are given back by the plot's next pass (0x5AB0C0) and are not concerned.

*Correction 2026-12-21 (impl-5881):* 6.3 called 0x441A90 "the terrain's list". It has one caller, 0x580F84, with ECX = 0xC8F908: it is the DynamicGeometry pool's clear.

### 7.4 Who should give it back, and whether 5872's mend can [C for the reading, I for the design]

**Who:** 0x441A90 itself, with the slots-used bound; the EXE gives back every other slot of this pool there. A code write to fix the bound is out (D228).

**The mend, the same way as the walls (design A of 6.4), in the same hook** (`setGameStarted(false)` with return address 0x580CF2, which runs before both steps above):

1. Read 0xC8F908 + 0x150 to + 0x15C. Used above a cap (say 65,536), a null array with used > 0, or live > used: refuse.
2. First pass, reads only: for every slot number below **used** that is not free: record below 131,072 and each non-zero buffer below 6,144, their use counts at least 1, the D3D pointer entries of the buffers not null,
   no number seen twice. Anything odd: give nothing back, one LOUD line, the part off for the process (as 6.4 step 4).
3. Second pass: **0x628FE0 for each of those slots**, with the slot number in a dword of our own (so the holders' own copies are not touched). After it the slot must read free and its three fields 0.
4. One line: slots given back, live and used before.

After this the live count is 0: step 1's 0x420380 finds every ring slot free and gives nothing back twice (0x628FE0 tests the free byte), and 0x441A90's loop runs zero times and clears the pool as before.
The holders (the plot entries' three slots, the ring list) keep their old numbers, exactly as without the mend: after the clear, used is 0 and 0x628FE0 does nothing for any number.
Nothing allocates in this pool between the hook and 0x441A90: its only allocators (0x604FD0, 0x676AE0) run from the per-frame function 0x6FBA80, not from 0x580C50 [C for the callers; that no frame runs inside
0x580C50 is I, as for the walls].

**Why "every slot" and not only the ones above the live count:** each 0x628FE0 lowers the live count and so moves 0x441A90's bound; and step 1 frees the rings after the hook. Giving every slot back is what 0x441A90 would do with
the right bound, and needs no guess about how many holes the end will make.

**Build table:** 0xC8F908, the pool fields +0x150 to +0x15C and the slot fields +0x0, +0xC, +0x10, +0x14 (a pattern over 0x441A90 and 0x628FE0, both short), the release 0x628FE0, the order site 0x580F7F
(MOV ECX, 0xC8F908; CALL 0x441A90). The carry to build 26577625 by `tools/exebuild/addr_match.py` was not done here.

**Estimate:** about 2 h for the code (an addition beside `proxy/src/proxy_wall_release.cpp` in the same hook, with its own refusals and log line), 1 to 1.5 h for the unit test (the made-up image of
`proxy/tests/wall_release` gets a DynamicGeometry pool and a clear with the live-count bound; failing first: one deck lost per end with one ring), one proxy build in both variants, and one live job
of about 70 min (job5872.py's arm with a probe of the pool's three counts at each rest; expected: both buffer pools +0 a load, used and live 0 after each end). About 4 to 6 h of agent work in all.
Which key: the owner's D432 approved `FixWallBuffers` for the walls; another release under it, or a key of its own (default 0 until the owner says), is the MC's call.

**Worth:** one handle of 6,142 in each buffer pool and one record of 131,072 a load (about 7 KB); with the walls mended the buffer pools would last about 3,500 loads. Harmless in practice, as the ticket says.

### 7.5 The record of material 93 (WorldCurrents): what is known

- From the dumps [L]: in each load one record of material 93 appears and stays unchanged in every later dump (arm s: records 14827, 14747, 13513 in loads 2 to 4; VP64 arm: 10630, 12213, 9470, 10213 in loads
  2 to 5). It names vertex buffer 1 (128 bytes: 4 vertices of 32 bytes) and index buffer 1 (24 bytes: 6 R32 indices), primitive count 2 (one rectangle), no texture, +0x7C = 1. Buffers 1 and 1 are not counted
  for it (their use count stays 1), so it costs a record and no buffer: with about 50,000 records live at rest, tens of thousands of loads for it alone.
- From the code [C]: the WorldCurrents material object is built by 0x774420 (+0 = 93, +0xC = the name, +0x10 = the global 0x2DE04C0, +4 = a program-set entry from 0x8C6A50, which is NOT a draw record: it fills an
  entry of the 0x30-byte table at 0x4C4A198). Its three constructors' callers are the material factory 0x4C62F0 (by material id) and 0x5A13F0 / 0x5F06A0. Material names reach ids by 0x66A150 for the asset
  loaders (eight callers).
- **Not found:** which object makes the record of material 93 at each load and why it names buffers 1 and 1. The search was stopped at its time box (the ticket's 3 h); a live read of the record's
  creator (a break on the record maker for material 93) or the asset that names `WorldCurrents` would settle it. Who should release it follows from that; a mend is not proposed.
