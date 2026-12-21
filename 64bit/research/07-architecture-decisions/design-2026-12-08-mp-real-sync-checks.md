# Real multiplayer out-of-sync checks under the 64-bit patch (design note, ticket 5368)

Ticket 5368 (R1 of `research/03-dll-engine-boundary/sync-archives-multiplayer.md` section 5), written 2026-12-08
12:12-12:27 EST by impl-5368 (account A) on branch `task-5368-mp-real-sync-checks` from main d867f375c. A design note for
the Architect, through the MC. **Nothing is built or run; no code before the MC accepts the design** (the ticket's
acceptance).

Marks: `[C]` read by this ticket in the source or file named on the line; `[C, by <file>]` a fact another ticket recorded,
cited and not re-checked; `[L, by <file>]` seen live by another ticket; `[I]` inferred, with what would confirm it. Nothing
here is `[L]` of this ticket. EXE addresses are DX11 VAs of build 4390913 that the knowledge base already holds; no
address of build 26577625 is written (D202). Nothing of the EXE was read for this note (D83): the EXE's behaviour comes from
`sync-archives-multiplayer.md` 3.1 and the interface catalogue's evidence; what that does not say is asked of the MC
(thread 5368, #36456) and listed as measurements M1 and M2 (section 8).
**Update 2026-12-08 (ticket 5380):** M1, M2 and M5 are answered by a static read of 4390913,
`research/03-dll-engine-boundary/sync-archives-multiplayer.md` 3.2 [C]. Form A and `post` stand; the apply
(`kRt_SyncApply`) is needed, but only for messages that differ. The statements below that waited on them are edited in
place, each with a one-line trace of what it said before.

DLL source read: the pin `b2690b0e1` (`deps/dll.lock`, describe Release-5.5-83-gb2690b0e1d) and upstream's tag `Release-5.5`
(b0bce8c2f) in the fork checkout `Community-Patch-DLL-x64` (`git show <rev>:<file>`), the read-only copy
`C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac/` for the FireWorks headers and `CvSerialize.h/.cpp`.

## 1. Result

- **Recommendation: build R1 in form A ("one round trip per received check", section 3), for lobbies in which every
  player runs the same VP64 build, together with a lobby marker that finds a mixed lobby at the game's start (section
  3.5).** R1 serves both halves at once (they must land together, `sync-archives-multiplayer.md` 5): the server's
  `send*SyncCheck` reach the EXE as posts, and `GetSyncArchive` returns a per-kind archive look-alike, built in the
  proxy against the VC9 headers it already compiles with, whose elements hand the peer's bytes to the server, where the
  DLL's own `compare` runs on its live variable.
- **Mixed lobbies (patched and stock players) stay unsupported** (section 6). Not for want of plumbing: the sync-variable
  lists of VP 5.5 and our pin are identical [C, section 2.2], so R1 would carry a stock peer's checks correctly. The
  block is the simulation: the fork carries fixes that change game results on purpose (A9, the path finder fixes;
  `architect-2026-11-30-upstream-compatibility.md` 6, discussed and not decided: "the same game plays out as on
  upstream's DLL: no", proposed "drop openly, rather than carry a switch per fix"), and multiplayer is lockstep, so a mixed game diverges whatever the checks say. With R1 such a game would show
  its divergence (VP's own desync lines and chat warning) instead of crashing; the marker stops it cleanly before turn 1
  with R2's message (ticket 5367), which stays as the backstop.
- **Why R1 is worth building for all-VP64 games**: today they run with no per-object check at all, only the game-level
  random-number check [L, by `tools/ifcat/evidence/5303/seen.tsv`: `RandomNumberGeneratorSyncCheck` seen in S8]. Stock
  VP's received check does more than log: upstream #13627 (in Release-5.5 [C, `git merge-base --is-ancestor`]) states
  that "a received sync check writes the sender's value into every sync var that differs", so stock games heal small
  divergences variable by variable, and VP's compare marks the game desynced, which sends the chat warning
  `TXT_KEY_VP_MP_WARNING_DESYNC` at the turn end (`CvSerialize.cpp` `CvSyncVarLogDesync`, `CvGame.cpp` the turn end's
  `isDesynced()` branch) [C]. Under the patch neither happens, so an all-VP64 game that diverges goes on diverging
  silently until something fails [I].
- **Cost** (section 5): about one round trip between the EXE and the server per received check message, plus one per
  received message that differs, for the apply (the EXE applies only after a difference, 5380; was "plus one per
  received message if the EXE applies the sender's values (M2)"), plus one per differing variable for its log text. A late
  Huge game's host sends some thousands of messages per turn end [I, M3 measures it]: a few milliseconds of IPC at the
  measured 0.8 us a round trip. The fallback that pulls value bytes one DLL read at a time (form B) costs a few hundred
  thousand round trips per such turn end (0.3 s spinning, 5 s on the kernel-event path) and is kept only as the fallback
  for a message whose prediction breaks (the EXE's read stream has a real size, 5380; was "kept only for a read stream
  without a size").

## 2. What is known

### 2.1 The mechanism and the patch today (summary of `sync-archives-multiplayer.md` 1-3, 7)

- Each `CvPlayer`, `CvCity`, `CvPlot`, `CvUnit` owns a `CvSyncArchive<T>` (an `FAutoArchive`) filled only in a network game.
  Send: the EXE calls `ICvNetworkSyncronization1::Sync{Players,Cities,Units}` at each turn end, once per machine, on the
  `ui` thread [L, by `interfaces-and-traffic.md` S8 and `seen.tsv` 5303: 6 calls in 3 turns on 2 machines]; the DLL
  writes each changed archive's delta (`FAutoArchive::saveDelta`: a 4-byte count, then per changed variable its 4-byte
  index and its value) and calls `gDLL->send{Player,City,Unit}SyncCheck`. `SyncPlots` has no call site in the EXE [C, by
  `tools/ifcat/evidence/5302/call-sites.tsv`: no row], so plot checks are never sent, by stock either.
- Receive: the EXE's handler for a received check resolves the object, calls its `GetSyncArchive()` (one call site per kind:
  city 0x52BA01 in 0x52B8F0, player 0x698EBD in 0x698E80, unit 0x43DFA4 in 0x43DE90, plot 0x6B7CBF in 0x6B7BA0 [C, by
  `call-sites.tsv`]) and runs its own compiled copy of `findMismatchedVariables` (0x83B9D0): read a count; per entry read an
  index, take the archive's list element at that index **with no bound check**, call the element's virtual `compare`
  (vtable +0x18) on the stream, keep it when false. A mismatch is logged with each variable's `debugDump` text (vtable
  +0x28), then the sender's values are applied through the EXE's compiled `FAutoArchive::loadDelta` (0x83B980: every
  entry of the message, element +0x08) [C, by `sync-archives-multiplayer.md` 3.1 and 3.2, all four handlers; was "handlers
  of city and player only", without the apply].
- Under the patch: the server never sends (the four `send*SyncCheck` are UNSERVED stubs); the proxy ends the game through
  the D118 report on the first `GetSyncArchive` (R2, ticket 5367, merged c9502d68d) [C, by 5367 section 7]. All-VP64
  games never reach it.

### 2.2 Facts this note adds [C, source as named]

| Fact | Where | Why it matters |
|---|---|---|
| Sync variables per kind at the pin b2690b0e1: player 580, city 345, unit 360, plot 1 (`m_eFeatureType`), 1,286 in all | `SYNC_ARCHIVE_VAR*` lines between `SYNC_ARCHIVE_BEGIN` and `_END` in `CvPlayer.h`, `CvCity.h`, `CvUnit.h`, `CvPlot.h` | sizes of the look-alike lists (section 3.1) |
| **The four lists are identical (names, types, order) in upstream's `Release-5.5` and the pin b2690b0e1** | the extracted lines compared with `cmp` (scratch only) | a VP 5.5 stock peer's indexes and value layouts mean the same thing to our DLL; the mixed-lobby block is the simulation, not the format (section 6) |
| Value types: 828 `int`, 243 `std::vector<int>`, 82 `bool`, 28 `std::vector<bool>`, 8 `CvString`, `fraction` (4) and `std::vector<fraction>` (4), maps, sets and one `std::tr1::unordered_map<YieldTypes,int>` | the same lines, tallied | most values are variable length (a count first), so only the DLL's own reader knows how many bytes a value takes; a byte compare in the proxy would be wrong for the unordered map, whose order is the STL's (section 4, form C) |
| One `SyncVars` struct per kind, so every object of a kind has the same list in the same order | `CvSerialize.h` `SYNC_ARCHIVE_BEGIN` / `SYNC_ARCHIVE_VAR` (the index is a `__COUNTER__` per struct) | one shared element list per kind is enough (section 3.1) |
| VP's `CvSyncVar::compare` reads the peer's value with the DLL's `operator>>`, compares with `==`, and on a difference calls `CvSyncVarLogDesync` (one `[DESYNC_DETECTED - FIRST/CASCADE]` line per variable and turn through `netMessageDebugLog`, then `setDesynced(true)`) | `CvSerialize.h` `compare`, `CvSerialize.cpp` | running the DLL's compare in the server gives VP's own desync log and, at the turn end, its chat warning through `sendChat` (served: the resync chat line of ticket 5125 [L, by `multiplayer-missing-dlc.md` 4]) |
| `loadDelta` of a variable writes the sender's value unless the variable is `SYNC_ARCHIVE_VAR_COMPARE_ONLY` (17 totals since #13627); nothing in the DLL calls `loadDelta` | `CvSerialize.h`; `grep loadDelta` over the DLL | the caller is the EXE (its compiled `FAutoArchive::loadDelta`), so the element's `loadDelta` (vtable +0x8) is reached on the receive path too [C, by `sync-archives-multiplayer.md` 3.2: after any difference, for every listed variable; was "I until M2"] |
| `FAutoVariableBase` virtual order: destructor, `load`, `loadDelta`, `save`, `saveDelta`, `clearDelta`, `compare`, `reset`, `name`, `setStackTraceRemark`, `debugDump`, `toString` (x86 slots +0x0 ... +0x2C); `FAutoArchive`: destructor, `getVariableName`, `setVariableName`, `debugDump(var)`, `stackTraceRemark(var)`, then the list (`std::vector`) and the changed set (`std::set`) | `FirePlace/include/FireWorks/FAutoVariableBase.h`, `FAutoArchive.h` | agrees with 3.1's +0x18 (compare) and +0x28 (debugDump) and with the list's first-element word at +8 (vtable, the VC9 vector's allocator word, `_Myfirst`); 32 bytes in all on x86 [C, by `proxy-design.md` 3, record dumps] |
| `FDataStream` is all virtual (`ReadIt`, `WriteIt`, `Skip`, `Rewind`, `GetPosition`, `SetPosition`, `GetSizeLeft`, ...); `FMemoryStream` adds the fields `m_pStart`, `m_pData`, `m_pStop`, `m_pEndOfBuffer`, two bools, pool and tag, 48 bytes on x86, and a non-virtual `GetBuf` | `FDataStream.h`, `FMemoryStream.h`; size [C, by `proxy-design.md` 3] | the proxy can make an EXE-readable `FMemoryStream` for `send*SyncCheck` (section 3.2); which members the EXE's send reads is M1 |
| The proxy is compiled against the VC9 headers (`_MSC_VER` 1500, `_CPPLIB_VER` 505, `_SECURE_SCL 0`) and imports `MSVCR90`, as the 32-bit DLL is | `proxy-design.md` 3 and 11.1 [C, by] | its `std::vector`, `std::set` and `std::string` have the EXE's layout and heap, so the look-alikes can be ordinary C++ objects of the proxy, not hand-laid bytes |

## 3. The design (R1, form A)

### 3.1 Receive half: the archive look-alike

- **One element list per kind**, made at the first `GetSyncArchive` of that kind: the server reports the kind's variable
  count N and each variable's name (one round trip per kind per session; `name()` returns a `const std::string&`, so the
  proxy keeps the names). Element i is a proxy object with the `FAutoVariableBase` virtual order (2.2) that knows its kind
  and index. The proxy defines it as its own class with that virtual order, compiled against the VC9 headers; it does not
  link FireWorks (D332: no closed library; the base constructors are library code).
- **The list's storage is longer than N.** The vector's size is N, but its storage holds N + P pointers: the P extra
  entries point to one *sentinel element* per kind whose every method ends the game cleanly (`MixedLobbyStop` with the
  reason "a player's game data does not match this one: a different Vox Populi version or a different patch build"). The
  EXE's compare reads `list[index]` without a bound (2.1), so an index from N to N + P - 1 lands on the sentinel instead of
  past the list. P = 4,096 (16 KB per kind) covers any list a VP version could add [I]; an index beyond it is still read
  past the storage, as stock does (no code write can bound it, D228).
- **One archive look-alike per kind** (a proxy object with `FAutoArchive`'s virtual order and layout: the five virtuals,
  the VC9 vector over the shared list, an empty VC9 set), holding the *current object* (the handle `GetSyncArchive` was
  called on) and the calling thread's id. `GetSyncArchive` sets both and returns it; it costs no round trip after the
  first of its kind. The handler calls the compare at once, on the same thread, and after a difference the apply on the
  same archive [C for all four handlers, by `sync-archives-multiplayer.md` 3.2; was "C for city and player by 3.1; M2 for
  unit and plot"]; the handlers call none of the archive's virtuals (they read only its list word at +8) [C, 3.2]; an
  element call from another thread, or with no current object, is a clean stop with a LOUD line (an EXE path this design
  did not foresee).
- **`compare` (vtable +0x18), form A.** At the first element call of a message the proxy reads the rest of the EXE's
  read stream in one piece (`GetSizeLeft`, `ReadIt`, then `SetPosition` back, as `proxy-design.md` 11.6 does for a sized
  stream) and sends it, with the kind, the object and the element's index, in one call `kRt_SyncCompare` (new). The server
  takes the DLL's real archive of that object (`CvSyncArchive<T>::getContents()`), runs the variable's own `compare` on a
  memory stream over the bytes, and goes on through the rest of the message (index, value, index, value, ... to the end of
  the bytes), answering per entry `(index, bytes consumed, equal)` and, for each differing variable, its `debugDump` text.
  The proxy then answers every element call of that message from the answer: check that the EXE asks for the predicted
  index at the predicted stream position, `Skip` the consumed bytes on the EXE's stream, return `equal`. A call that does
  not match the prediction (an unexpected position or index) drops the cache and falls back to form B for the rest of the
  message. The server's compares run in the EXE's order, so VP's desync lines come out as in stock.
  **Feasible as designed [C, 5380, `sync-archives-multiplayer.md` 3.2]:** the read stream is the EXE's own `FMemoryStream`
  (vtable 0xB89728), a copy of exactly the archive payload (the message's deserializer puts every remaining byte of the
  net message into it, so nothing follows the last entry); `GetSizeLeft` (+0x34) is real (`GetEOF` - `GetPosition`),
  `ReadIt` and `SetPosition` (`Rewind` + `Skip`) are real. One constraint: `ReadIt` and `Skip` past the end **throw a C++
  exception** in the EXE, so the proxy reads exactly `GetSizeLeft` bytes and never `Skip`s past the server's
  `bytes consumed`.
- **`compare`, form B (fallback, for a read stream without a size).** A pull session per element (`kRt_StreamOpenPull`,
  `save-load-time.md` 2): the server runs the variable's `compare` on a pull stream that fetches exactly the bytes the
  DLL's reader asks for from the EXE's stream, one round trip per DLL read (2.6 bytes a read on average in a save load [L,
  by `save-load-time.md` 3.2]).
- **`debugDump(callStacks)` (+0x28)** returns the text the server sent with the compare's answer (form A) or asks for it
  (form B), as a VC9 `std::string` on the shared heap. Only differing variables reach it, and only while the EXE's
  `net_message_debug.log` is open; the vector it gets is the **sender's** call-stack list carried in the message [C, 3.2]
  (empty from a release DLL).
- **`loadDelta` (+0x8): the EXE calls it** [C, 5380; was "if the EXE calls it (M2)"]. After any difference the EXE
  rewinds the stream and runs its `FAutoArchive::loadDelta` over **every entry of the message** (not only the differing
  ones); city, player and unit always, plot only under a player test that never runs (plot checks are not sent). The same
  two forms, with `kRt_SyncApply`: the server runs each listed variable's `loadDelta`, which writes the sender's value into
  the DLL's live state (VP's own behaviour since #13627, compare-only totals excepted). Form A batches a whole message's
  apply into one round trip, as for the compare; the server can keep the compare's bytes and answer the apply from them.
  Like the compare, the EXE's apply indexes the list with no bound, so the sentinel padding covers it too.
- **`name()` (+0x20) is served** from the cached names: the unit handler asks it of each differing variable (log open
  only) to find `CvUnit::m_iX` / `CvUnit::m_iY` and, if one differs, moves the unit between plots through the DLL
  (`ICvPlot1::RemoveUnit` / `AddUnit`, ordinary proxied calls) [C, 3.2].
- **Every other slot** (`load`, `save`, `saveDelta`, `clearDelta`, `reset`, `toString`, `setStackTraceRemark`, the
  archive's `getVariableName`, `setVariableName`, `debugDump(var)`, `stackTraceRemark(var)`) answers the safe value
  (`getVariableName` NULL as VP's archive does, the others empty or nothing) and logs one LOUD line naming the slot. The
  read found no EXE use of any of them on the receive path (5380; was "M2 says which of them the handlers call;
  `toString` and `debugDump(var)` may need serving like `debugDump`"); the LOUD line stays as the guard for a path it
  missed.

### 3.2 Send half: serving `send*SyncCheck`

- **Server**: hand-written bodies for the four `send*SyncCheck` (the generator marks them unmarshallable: `stream`,
  `stl`): take the DLL's `FMemoryStream` bytes (`GetBuf()`, `GetEOF()`), the object's ids (player, id; plot x, y) and the
  call-stack pairs (empty in a release DLL, `Sync*` pass a fresh vector [C, `CvPlayer.cpp` / `CvCity.cpp` / `CvUnit.cpp`
  `Sync*`]), and post them (`policy-table.tsv:292-296` target `post`; net sends are posts, `proxy-design.md` 5).
- **Proxy**: on draining the post, build an `FMemoryStream` look-alike over the bytes (the header's 48-byte layout and
  virtual order) and an empty VC9 `std::vector<std::pair<std::string,std::string>>`, and call the EXE's own
  `ICvEngineUtility1::send*SyncCheck` with them. The EXE packs and sends the message as for a stock DLL. **What the EXE
  reads [C, 5380, `sync-archives-multiplayer.md` 3.2]:** only the stream's word at +0x14 (the inlined `GetBuf()`, the
  buffer start in the EXE's layout) and the virtual `GetEOF()` (+0x30), and the vector's first and last element words
  (+4, +8; empty = equal); it copies all of them into a message on its stack before it returns, so the look-alikes need
  to live only for the call. (Was: "its fields set so that both the virtual reads and a direct `GetBuf`-style read of
  `m_pStart` give the bytes", with the members left to M1.)
- **`post` confirmed** [C, 5380]: the four sends and their callees to depth 2 make no call into the DLL (the net layer
  below the EXE's hand-off was not read). (Was: "If the EXE's send calls back into the DLL, the four become `sync` instead
  of `post` (one round trip per sent message; M1).") Plot: served for completeness; never called (2.1).

### 3.3 Server pieces

- `kRt_SyncInfo(kind)`: N and the names, from any live object's archive of that kind (all share one list, 2.2).
- `kRt_SyncCompare(kind, handle, first index, bytes)` and `kRt_SyncApply(...)`: as 3.1; refuse an index >= N with a
  "different list" answer, which the proxy turns into the sentinel's clean stop.
- The compare reads DLL state on the server thread that serves the EXE's `ui` channel, while the core channel may be in
  the DLL's turn; the stock DLL is read from the EXE's handler thread the same way, and one EXE thread maps to one server
  thread (`proxy-design.md` 14 item a) [I that nothing more is needed; M4 checks it].

### 3.4 Rules this keeps

- D228: no write to the EXE's code or `.rdata`; the EXE only receives objects of the proxy (vtables of the proxy).
- D83: the design uses the EXE's behaviour as the knowledge base describes it; the look-alikes are built from the SDK
  headers in the DLL's source, not from the EXE.
- D118 / D240: every failure path ends in R2's stop and report; none returns a half-made archive.
- D239: nothing here changes a save.

### 3.5 Finding a mixed lobby at the start (the lobby marker)

- Each VP64 machine puts a marker carrying its build id where every peer sees it before turn 1: the host as a named
  pregame game option `VP64_Build=<id>` (the carrier idea 0458 proposes for gameplay keys, carried to peers by the net
  init info [C, by `idea-0458-third-extras-category.md` 4.1]); a joiner as a player option of its own player
  (`ResponsePlayerOption` is seen in the front end [L, by `interfaces-and-traffic.md` S8]).
- At the game's start each VP64 machine checks every human player: a missing marker (a stock or patch-off peer) or a
  different build id ends the game with R2's message before turn 1, instead of at the first sync check. Whether player
  options of unknown names reach the peers, and whether a stock DLL ignores them, is M6.
- With R1 in place, R2's stop moves from `GetSyncArchive` to the marker check and the sentinel element; the four hooks
  serve.

## 4. Options compared

| Form | What | For | Against |
|---|---|---|---|
| **A** (recommended) | per message one transfer of the rest of the payload, the DLL's compare in the server over all entries, the proxy answers the elements from the reply | exact (the DLL's own reader and `==`); about one round trip per message; VP's desync lines and warning come free | a prediction cache to check per call (the sized read stream it needs exists: `GetSizeLeft` is real, 5380; was "needs a read stream that reports its size (M2)") |
| B | per element a pull session, the DLL's compare on a pull stream | exact; works on a stream without a size; the same code as save loads | one round trip per DLL read: ~0.4 M per late-game turn end on the receiving machine (section 5) |
| C | the server sends each kind's type descriptors once; the proxy decodes and compares bytes itself against a snapshot of the object's values | no round trip per variable | not exact: `fraction`, the unordered map (order is the STL's) and any `==` that is not byte equality; a second reader of 60-odd value types to keep in step with VP; no VP desync line, no apply |
| R2 alone (today) | the clean stop; no sync checks | built, safe | all-VP64 games keep no per-object check and no healing |
| R4 | a sync channel of the servers' own, outside the EXE's net layer | no EXE objects to imitate | a network stack, ports and NAT of our own; out of the project's scope (the EXE owns networking) |
| R3 | an index-proof dummy | none | rejected in `sync-archives-multiplayer.md` 5; the sentinel padding of 3.1 keeps its one useful idea |

## 5. Cost per turn end

Who sends what (DLL `Sync*` [C]): each machine its active player's archive and its own cities and units with changes;
the host also every living AI player's archive, cities and units. Every other machine receives each of those messages.

| Item | Per message | Note |
|---|---|---|
| Sender: server -> EXE | one post (payload + ~16 B of ids), drained in the `Sync*` call's return | no round trip of its own (`post` confirmed by 5380; was "one per message if `sync` (M1)") |
| Receiver: `GetSyncArchive` | 0 round trips (the kind's list is made once per session) | |
| Receiver: compare, form A | 1 round trip carrying the rest of the payload | form B: one per DLL read, payload / 2.6 B |
| Receiver: apply (the EXE applies after any difference, 5380; was "if the EXE applies, M2") | 1 round trip (form A), only for a message that differs | the whole message is applied, not only the differing entries |
| Receiver: differing variable | its text rides on the compare's answer (form A) | only when out of sync |

Sizes, estimated for a late Huge game's host (`[I]`, M3 replaces them): about 60 AI players (21 majors and 41 city
states in `idea-0594-massive-maps-stage1.md`'s setup) at 1-4 KB each, 400-600 cities at about 1-2 KB, 2,000-4,000 changed units at about
50 B (position, moves, damage): some 3,000-5,000 messages and about 1 MB per turn end. The receiving machine then makes
3,000-5,000 round trips in form A (2-4 ms at 0.8 us [L, by `save-load-time.md` 3.2, the pull round trip on the
workstation]; 40-70 ms on the kernel-event path of 13.2 us [C, by `save-load-time.md` 1]) plus the DLL's own decode of
1 MB in the server (milliseconds [I]); an apply only for the messages that differ (none in a game in step; 5380, was "twice that with apply"). Form B: about 400,000 round trips (0.3 s at 0.8 us, 5 s at
13.2 us). The network bytes are the stock game's; the EXE's own handler work is the stock game's. A 2-human game's
joiner sends only its own objects (tens to a few hundred messages).

## 6. Mixed lobbies

| Lobby | With R1 | Supported |
|---|---|---|
| Every player on the same VP64 build and VP version | real checks, VP's warning and its healing (the EXE applies, 5380) | **yes**, the target |
| VP64 players on different VP64 builds | lists identical while the VP version is the same (2.2) but rules may differ (pins carry different fixes) | no: the marker stops it (3.5) |
| A VP64 player and a player on stock VP 5.5 (no patch, or `mode=off`) | the checks would be carried correctly (identical lists, 2.2), but the two DLLs play different games: the fork's fixes change AI decisions on purpose | **no**: lockstep diverges; at best a game of desync warnings, healed values and the EXE's forced resyncs (a city "which does not exist locally" sets the force-resync flag, 3.1) [I] |
| A VP64 player and a different VP version | lists may differ: indexes mean other variables | no: the marker; the sentinel catches indexes past our list |
| Gameplay Extras that differ per machine | rule 1 of `idea-0458-third-extras-category.md` 5 (one value from the host) | no, by that rule |

What would make the stock-and-patched lobby supportable: an x64 DLL that plays exactly like upstream's 32-bit DLL of
the same version (no carried rule-changing fix, or every such fix behind a per-game switch that the host turns off for
everyone), plus x86/x64 identity of the same source, which the project's D10 identity runs give for the fork's own builds
[C, by `idea-0458-third-extras-category.md` 6, rule G1: the D10 statistics identity x86 pin = x64, D164]. The Architect's 2026-11-30 note (section 6, discussed, not
decided) proposes dropping that promise openly rather than carrying a switch per fix. So: **not supported, stopped cleanly and early; the player-side rule stays "all players on the 64-bit patch,
or none".**

## 7. Risks

1. **The EXE uses more of the archive than 3.1 read**: answered by 5380 (`sync-archives-multiplayer.md` 3.2): the
   apply path and `name()` are used and are now in 3.1 of this note; no archive virtual and no other element slot is
   called on the receive path. Every unforeseen slot still logs LOUD and stops cleanly. (Was: "archive virtuals, other
   element slots, the apply path, a different shape in the unit handler. Mitigation: M2 before code".)
2. **The read stream has no size**: ruled out by 5380 [C]: `GetSizeLeft` is real and the payload is exactly the
   archive bytes. Form B stays only as the fallback for a broken prediction. (Was: "form A impossible: form B only,
   0.3-5 s per late turn end ... Mitigation: M2 answers it".)
3. **Stream position drift**: if the server's reader consumes a different number of bytes than the sender wrote, every
   later index is read from value bytes (`sync-archives-multiplayer.md` 3.1 rank b). Same build on every machine (the
   marker) removes the cause; the sentinel and the server's index check turn the out-of-range case into a clean stop.
4. **Heap and layout**: the look-alikes must match VC9 exactly; a test with the 5367 stand-in (which loads the built
   proxy as the EXE does and calls the slot) reads the returned objects back word by word before any live run.
5. **The apply changes DLL state from the receive thread** (as stock does): the EXE does apply (5380 [C]; was "only if
   M2 shows the EXE applies"); the same race as stock [I], M4 checks it.
6. **Turn-end time on huge games**: form A's estimate is small, but M3's real message counts decide; a per-message
   round trip on the kernel-event path is the worst case.
7. **Two releases in the field**: a VP64 build with R1 sends sync checks; a VP64 build without R1 (0.1b7h1 and earlier)
   in the same lobby would receive them and stop through R2 (5367's build) or crash (older). The marker (3.5) names it;
   the release notes should say that every player updates.
8. **The unit handler's own follow-up after an apply** (5380 [C]): the EXE calls its own engine utility's
   `GameplayUnitDestroyed` then `GameplayUnitCreated` for the unit, to rebuild the unit's graphic, and (only while
   `net_message_debug.log` is open) moves the unit between plots through the DLL. On the product path the server draws
   the units (D80/D144), so these EXE-side calls may not reach the server's unit scene: a healed unit could keep its old
   picture until the next unit event [I; check in the live test of section 9 item 3 with a forced position divergence].
   Stock already writes a healed position without the plot move when the log is closed (`sync-archives-multiplayer.md`
   3.2); R1 keeps the stock behaviour and does not fix it.

## 8. What must be measured before any code

| # | What | How | Decides |
|---|---|---|---|
| M1 | The EXE's four `send*SyncCheck`: which stream members they read (virtual or the fields behind `GetBuf`), whether they read the call-stack vector, whether they call back into the DLL | static read on 4390913 (asked of the MC, #36456; a desk GAP of about 10 minutes) | the stream look-alike's fields; `post` or `sync`. **Answered 2026-12-08 (ticket 5380, `sync-archives-multiplayer.md` 3.2) [C]:** only the buffer word +0x14 (inlined `GetBuf`) and virtual `GetEOF` (+0x30); the call-stack vector is read (first/last words) and copied into the message; everything is copied before the call returns; no call into the DLL to depth 2 (the net layer below the hand-off not read): **`post`** |
| M2 | The four receive handlers beyond the compare: `loadDelta` (apply) and its condition; archive and element virtuals called; the read stream's class and whether `GetSizeLeft` is real; what a mismatch sets (force resync or nothing); the unit and plot handlers' shape | the same static read (#36456) | form A or B; whether `kRt_SyncApply` is needed; the LOUD-slot list. **Answered 2026-12-08 (5380, 3.2) [C]:** after any difference all four apply (`FAutoArchive::loadDelta` 0x83B980 over every entry, element +0x08; plot under a player test, never sent); element slots used +0x08, +0x18, +0x20 (unit, log open), +0x28 (with the sender's call stacks, log open); no archive virtual; read stream = the EXE's `FMemoryStream` (vtable 0xB89728), a copy of exactly the payload, `GetSizeLeft` real, read past the end throws; a mismatch sets nothing (force resync only for a missing city, unit or plot); unit and plot handlers have the same shape, the unit one adds a plot move and a graphic rebuild (risk 8): **form A, `kRt_SyncApply` needed** |
| M3 | Messages and bytes per turn end per kind, host and joiner, early (turn 5) and late (turn 300+) | a stock game between two test copies (no patch): the EXE's `net_message_debug.log` `Net SEND ... size=` lines of the sync-check messages; or the server's UNSERVED counters on today's product plus a byte tally | section 5's numbers; whether form B is tolerable |
| M4 | That the receive handler's calls come on the `ui` channel and that the server's compare there needs no lock beyond stock's | a stand-in test (5367's) plus one live two-machine run with R1 | risk 5 |
| M5 | That a stock game applies sender values (#13627's claim) | M2's read, or a stock game's `[DESYNC_DETECTED]` lines followed by matching values | whether R1 must apply. **Answered 2026-12-08 (5380, 3.2) [C, static; not live]:** yes: the EXE calls each listed variable's `loadDelta`, and VP's `loadDelta` writes the sender's value unless compare-only [C, `CvSerialize.h`]: **R1 must apply** |
| M6 | That a player option or pregame option of an unknown name reaches every peer and is ignored by a stock DLL | one two-instance lobby with the marker set through the Lua channel | the marker's carrier (3.5) |
| M7 | Round-trip time on the `ui` channel during a turn end, spinning or kernel event | the server's call table (`proxy-calls.tsv`) of the M4 run | section 5's per-message cost |

M1, M2 and M5 need no game; M3 needs only stock games; none needs code of R1.

## 9. Work after the MC accepts (drafts; the MC numbers them, COMMON rule 26)

1. **The static read** (M1, M2, M5): a desk GAP read; result into `sync-archives-multiplayer.md` 3. **Done: ticket
   5380, 2026-12-08, section 3.2 there.**
2. **The measurement** (M3, M6): stock two-instance games on the test copies; result into the same file.
3. **R1 proxy and server** (form A, form B fallback, the sentinel, the send half): `proxy/src/proxy_sync_archive.cpp`,
   `server/src/remote/` new bodies, `ipc` message ids; tests: the 5367 stand-in extended (the returned archive's words,
   a recorded payload compared both ways, an index past N, a payload cut short), and a live all-VP64 two-machine game of
   10 turns with a forced divergence (a Lua change on one machine) that shows VP's desync line and warning. About 20-30 h.
4. **The lobby marker** (3.5) with the R2 message moved to it: about 6-10 h after M6.

## 10. Not verified

- About the EXE, after 5380's read (`sync-archives-multiplayer.md` 3.2): the net layer below the send hand-off; whether
  a C++ exception from a read past the end is caught; the plot apply's player test; anything live. (Was: "Everything
  about the EXE beyond `sync-archives-multiplayer.md` 3.1 (M1, M2)".)
- The message counts and sizes of section 5 (estimates; M3).
- That the identical lists of Release-5.5 and b2690b0e1 also hold for the pin the next release ships (re-check at each
  pin move with the same `cmp`).
- That form A's prediction holds for every message (that the payload ends with the last entry and carries nothing after
  it): the fallback to form B covers a mismatch.
- No live run of anything here.
