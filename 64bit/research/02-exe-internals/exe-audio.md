# The EXE's audio: the Sound trigger's path, scripts, handles, loops, and the Miles import-slot log

Ticket 4797 (epic 0042, route S spike S-A; the Architect's note `../07-architecture-decisions/architect-2026-11-20-route-s-combat.md`
1.2 and 5, premises A1, A2, A3 / ASK-1). Written 2026-11-20 from 03:15 EST by w5-0042 (team-0042, account B). This is
the knowledge base's first description of the EXE's audio system (before it: `disable-systems-and-masks.md` row 10,
"kept on, never probed").

Sources and marks: `[C]` read by hand with llvm-objdump in the analysis copy of the **old build** (4390913, PE stamp
0x546CD0A8, checked before reading), strings and immediates only, written here as behaviour (D83: no decompiler
output); `[D]` read from the install's own files at run time on the test instance copy c5h-b (`install\` and its
`Documents\My Games` mods; counts and names only, no content committed); `[L]` measured live (section 9, with its run);
`[I]` inferred. Addresses are VAs of the old build at ImageBase 0x400000. No address of build 26577625 is written here
(D202); the entries epic 0590 must carry are named in section 8.

## 0. Answers in short

- **A1 holds [C].** A clip's Sound trigger does not play anything on the thread that fires it. Its listener (0x4C4430)
  puts a 0x80-byte record of type **0x15** on the 4 MB "A" queue (`message-queue-and-fixed-buffers.md` 1). On the main
  thread, when the queue is pumped, the type-0x15 listener (0x74C620) resolves the record's script and makes **one
  call that takes a script index and a world point: the game audio object's 3D play, 0x8DC7F0** (thiscall on the object
  held at 0x5F54F34; 11 stack arguments), which wraps the firesound library's `FAudioManager::Do3DSound` (0x90BD00,
  thiscall on the object held at 0x606BAF0). It returns a pointer to the started sound object (an `FSound`), or 0.
  **Confirmed live [L, section 9]:** the shell's prototype made that call with a script index and a plot's world point
  and the sound started (the same Miles chain as a trigger's sound), looped, and stopped on the prototype's stop.
- **How a script is named [C, D].** Scripts are rows of `Script3DSound` in the install's `*3DScripts.xml` files (236
  files, 17,962 rows `[D]`), each with a `ScriptID` name (`AS3D_...`) that points through `SoundID` at a sound define
  (`AudioDefines.xml`: `SoundID` -> file name, load type). The database copies them into `Audio_3DSounds` /
  `Audio_Sounds` (the EXE's query strings `[C]`). At run time a name becomes an index through
  `FAudioManager::GetAudioTagIndex` (0x908A80; kind 4 = `AUDIOTAG_3DSCRIPT` of `CvEnums.h`, the name lower-cased and
  hashed); the trigger records carry the hash instead and use the by-hash form (0x908C40). The DLL's
  `ICvEngineUtility1::GetAudioTagIndex` (slot 127) reaches the same table, so the shell can name scripts with no EXE
  address of its own.
- **A2 holds [C, L], with one caution.** The started sound is an `FSound` object from a fixed pool; the EXE keeps it and
  stops it through `FSound::Stop` (0x90EDE0, thiscall, no arguments) or fades it out through 0x90EB90 (thiscall: fade
  time in seconds, 0.0, 0). The caution: the pool reuses the object after the sound ends `[I]`, so a held pointer must be
  checked (section 4.3). **A loop is a property of the script** (`bLooping`: 3,871 of 3,943 rows that set it say True
  `[D]`; the trigger's call has no loop argument `[C]`). Looping unit sounds are kept alive by a **heartbeat**, not by a
  stop: a looping script started by a unit trigger enters a 64-slot table and is faded out when the same unit has not
  triggered it again for `fUnitLoopHeartbeatLength` (0.07 s) or, while the unit fights, `fUnitLoopCombatHeartbeatLength`
  (0.1 s), with a fade of `fUnitLoopHeartbeatFadeLength` (0.5 s) (`AudioParams.xml` values `[D]`; section 4.2).
- **ASK-1 / A3 [D]:** the install's 673 trigger files and the 18 in the instance's mods carry **no StopSound row** (no
  trigger of a stop type, and no file contains the class name). The EXE has the class (`FTimedTriggerStopSound`) and a
  listener for it (type 0x16, which stops every tracked sound of the unit), but no shipped file uses it. A3 holds in its
  first form: the controller has no StopSound to emit.
- **E1 vs E2 [C]:** the EXE registers no positional audio event for Lua: its only play event is `AudioPlay2DSound`
  (a 2D script by name), beside `AudioVolumeChanged`, `AudioDebugChangeMusic` and the two playlist events. **E2 is the
  entry**: the play of A1 and the stop of A2: the Architect's two entries, four rows of epic 0590's table with the play's object and the fade (section 8).
- **The instrument** for 0599: a 32-bit DLL that hooks the EXE's 68 mss32 import slots by name (15 of them logged) and
  writes one tab-separated line per Miles call (section 5). Built under `proxy/evidence/0042/4797/`, not product code.
- **Live, three stock melee fights [L, section 9]:** every unit sound that reached Miles was a looping script (Miles
  loop count 0) started through the 3D play and ended by the audio manager's own `AIL_end_sample` 0.12-0.25 s after
  `EndCombatSim` at the latest; nothing played on after a fight (0599's fault was not reproduced, as 4771's S2). Only four
  3D voices were ever used, and all four were busy at times. The one-shot unit scripts tried (attack and victory vox,
  sword swing) were refused by the play rules before any voice was taken. *Why, read 2026-11-21 (ticket 4734,
  section 12) [C, D]: the play rules refuse every script that is neither looping nor music while its sound type's
  effective volume is at most 0.01, and every test instance has `Effects.Volume = 0` (and the other three sliders 0) in
  its `UserSettings.ini`. Stock on the instances therefore starts only loops (all 318 sample lives of 0599 too); a
  player with the effects slider above 0 gets the one-shots. Replaced: "why is not read".*

- **War or peace music (ticket 5523, section 15) [C, L]:** the in-game music manager polls the active team's
  `ICvTeam1::GetAtWarCount(false)` once a second (0x6406E0) and plays its War playlist while the count is above 0;
  nothing else of the game state decides it. Live on VP 5.5.1 (Windows), 0.1b8h1 reads it as stock does: fork #83's
  "no war music" was not reproduced. Since ticket 5525 (section 15.5) the proxy writes that state into `vpproxy.log`
  (`music state (...)` lines: at-war byte, list in use, leader-screen player, both poll gates, the last answer and the
  calls since the previous line), so a player's `Logs/VP64` shows what the EXE saw.

## 1. The pieces [C]

| Layer | What | Where |
|---|---|---|
| Miles Sound System | `mss32.dll` in the game folder; 68 imports by name, slots 0x9D6D34-0x9D6E40 (4 bytes each, order of `pe.txt`) | every slot is referenced by exactly one thin wrapper in 0x920B30-0x923840 (16 for `AIL_stream_sample_handle`) |
| firesound `FAudioSystemMiles` | owns the Miles driver, allocates **all 2D and 3D sample handles once at start-up** (`AIL_allocate_sample_handle` has one call site, in the start-up path: "Initializing 3D samples..."), and plays, stops, pauses, loops, positions them by (type, index) through a vtable ("FAudioSystemMiles::StopSound: Illegal index", ...SetSoundLooping, ...Set3DSoundPosition) | strings 0xAA31A0-0xAA3DA8 |
| firesound `FAudioManager` | scripts, sound defines, contexts, the sound object pools, `DoSound` (2D, 0x90BB70), `Do3DSound` (0x90BD00), `GetAudioTagIndex` (0x908A80 by name, 0x908C40 by hash), the audio parameters (`fUnitLoop...` at +0x114/+0x118/+0x11C, read by 0x907620) | object pointer at **0x606BAF0**; strings 0xA9E268-0xAA0700 |
| firesound `FSound` | one playing sound `[offsets C, meanings I]`: +0x04 sample type, +0x14 sample index, +0x18 state bits, +0x20 the requested loop count (0 = no loop; set by `FSound::SetLooping` 0x90E850, read by 0x90E840 "is looping"; corrected 2026-11-20 from "non-zero while it holds a voice"), +0x28 "stopping", +0xA4 its script data (+4 of which is the script's index), position at +0xA8..+0xB0 | methods 0x90E640-0x90F0A9, 0x919A40-0x919DB5 |
| `FAudioGame` (FireEngine2) | the game-facing audio object: the 3D play 0x8DC7F0, the 2D play 0x8DB7F0, the soundscape play 0x8DBA40, the tag lookup 0x8DBA20 (by hash), the unit-loop table and heartbeat (section 4.2); constructed at 0x719433 (0x46C bytes, vtable 0xA99630) | object pointer at **0x5F54F34**; +0x34 "initialised" byte |
| the App (`cvAudioManager.cpp`, `cvAudioSystem`) | loads the database's audio tables and the XML scripts, mod and DLC scripts, options, the Lua debug calls (`BeginAudioLogging`, `GetAudioLog`, `GetSoundInstanceInfo`, ...) | strings 0xA72E8C-0xA75A9C |
| the Audio system key | `[DisableSystems]` bit 0x400; its start-up 0x570100 builds the system object 0xC957A0 | `disable-systems-and-masks.md` 2 |

## 2. The Sound trigger's fire path (A1) [C]

1. **The listener.** The Granny timed-trigger system calls the Sound trigger's listener **0x4C4430** (vtable slot at
   0xA3C5B0, beside the strings "SoundEffect" / "Triggers a sound effect event when fired"). It computes the trigger's
   attachment-bone transform with 0x6FC7B0 (`crash-load-8e81c3.md` 4), takes the trigger's script hash (listener
   +0xA4), applies a variation through 0x4981B0 when the unit's member has one (`$(WEAPON)`-style; with no variation
   found it logs "ERROR: Can't find sound trigger for a variation of '%s'"), and asks 0x8DBAB0 what kind of script
   the hash names (it calls `FAudioManager` 0x908D50; 0 = none, which logs "Can't find sound trigger for '%s'").
2. **The record.** For a known script it reserves a record of **type 0x15** on the 4 MB "A" queue (writer 0x6EF2C0:
   0x80 bytes, 0x10-byte header `[0x80][0x15][0][0]`) and fills the payload: +0x00 the script hash, +0x04 and +0x08
   1.0 (defaults left), +0x0C 0, **+0x10..+0x18 the world position** (the bone's position, or the context's position
   when the trigger has no bone), +0x1C the unit's index in the unit simulation array (0x2D6F5F8), +0x20 a second id
   from the trigger context, +0x24 a byte from the listener (+0x28). The same thread does nothing else with audio.
3. **The handler (main thread).** 0x6D9CE0 registers six listeners of one object on the "A" manager when the game view
   starts; type 0x15's is **0x74C620** (list at 0x1A0E4B4, registered through 0x88F850). It returns at once when
   `FAudioManager`'s test 0x9067B0 says so `[I: audio paused or off]`. It asks the script's kind again (0x8DBAB0):
   - kind 1 (a 2D script): the index by hash (0x8DBA20 with `AUDIOTAG_2DSCRIPT` 3), then the 2D play 0x8DB7F0;
   - kind 3 (a soundscape): `AUDIOTAG_SOUNDSCAPE` 5, then 0x8DBA40;
   - **kind 2 (a 3D script, the unit sounds): the index with `AUDIOTAG_3DSCRIPT` 4, a test of the unit
     (0x53D890: **the tier test of section 13**, the trigger's `tier` against the unit's figure count; *corrected
     2026-11-21 by ticket 4737, was "`[I: visibility]`"*; when it fails the sound is not started, and a flag on the
     handler's object decides whether it is recorded), the unit-loop test 0x8DB850 (section 4.2: an already running loop of this unit and script is renewed
     instead of started), then the 3D play 0x8DC7F0, then 0x8DB910 records the sound in the unit-loop table when the
     script loops for a unit (or the handler's flag says so).**
4. **The call.** `FAudioGame` 3D play **0x8DC7F0**, thiscall on `[0x5F54F34]`, `ret 0x2C`. Arguments as the trigger
   passes them, in order: script index; a reference-counted context pointer (0 from the trigger); a pointer to the
   world position (3 floats, x, y and z with z up, the order of Lua's `HexToWorld`; `Do3DSound` hands Miles (x, z, y));
   **-1.0** (the float constant 0x9EE11C; "the script's own value"); an int (-1); -1.0; -1.0; a factor (-1.0, or 0.0 for
   a unit loop while that unit fights; a value above 0 starts a fade-in through 0x90EAC0 `[C]`); -1; -1; -1.
   *(Corrected 2026-11-20 by the live stack dump of section 9: the first draft read the constant 0x9EE11C as 1.0. With
   1.0 in those places the call returns 0 and nothing starts, measured live; with -1.0 the sound starts.)* The values
   the trigger passed, read live from the stack in three fights: `(index, 0, &pos, -1.0, -1, -1.0, -1.0, 0.0, -1, -1,
   -1)`, and on to `Do3DSound` `(index, 0, 0, &pos, 0.0, -1.0, -1, -1.0, -1.0, -1, 1, -1, -1)` `[L]`. It returns the `FSound`
   pointer or 0 (0 also when the script did not load: it then marks the index in a set at object +8). Inside, it hands
   over to `Do3DSound` (0x90BD00, `ret 0x34`), which: refuses when the manager is not initialised ("Audio MGR not
   init'd."); finds the script data (0x907080); applies the script's play rules (0x908260: the volume knob of its sound
   type, `DontPlayThisSoundEver` / zero max volume, `PercentChanceOfPlaying`, the instance caps; the "INFO:
   FAudioManager::DoSound()" messages); takes an `FSound` from the 3D pool (0x90B240; "Could not alloc 3D sound
   object from shared pool!"); sets volume, pitch and position; does not start a sound beyond its cut-off distance
   ("INFO: Not starting sound ID '%d' - too far away."); and starts it (0x90FBC0), down to `FAudioSystemMiles` and
   Miles (`AIL_set_named_sample_file`, `AIL_set_sample_3D_position`, `AIL_start_sample`; section 5).

So a call from the shell with a script index and a world point, on the main thread, is the same call the Sound
trigger makes, with stock's attenuation, volume options, script rules and voice limits. What the trigger adds around
it (the tier test of section 13, the unit-loop table) is the trigger's own policy; under route S the server owns that policy
(the Architect's note 1.4-1.6).

## 3. How a script is named [C, D]

- **Files [D]:** `Assets/Sounds/XML/*3DScripts.xml` and the DLC folders' `Sounds/XML/*3DScripts.xml` (236 files),
  root `Script3DSounds`, rows `Script3DSound` with `ScriptID`, `SoundID`, `SoundType` (a volume knob, `GAME_SFX` for
  units), `iMinVolume`/`iMaxVolume`, `iPitchChangeUp/Down`, and optionally `bLooping` (3,943 rows), `bDontTriggerDuplicates`
  (3,325), `iDontPlayMoreThan` (6,237), `bStartFromRandomPosition` (3,816), `iPercentChanceOfPlaying` (326),
  `iMin/MaxTimeMustNotPlayAgain`, `fMinDistance` (90), `bOnlyTriggerOnUnitRuns` (49), `bDontTriggerDuplicatesOnUnits`
  (35), `bIsMusic` (12). Sound defines (`SoundData` in `*AudioDefines.xml`): `SoundID` -> `Filename` (no extension),
  `LoadType` (`DYNAMIC_RES`, ...), `bDontCache`, `bOnlyLoadOneVariationEachTime`. Sound files: `Resource/Common/SoundData.fpk`
  and loose `.wav` / `.ogg` / `.mp3` under `Assets/Sounds/` (streamed ones in `Streamed/`). The 2D scripts
  (`*Audio2DScripts.xml`) and the soundscapes (`AudioSoundscapeScripts.xml`) have the same shape.
- **Database [C]:** the App reads `Audio_Sounds` joined with `Audio_SoundLoadTypes`, `Audio_2DSounds`, `Audio_3DSounds`
  (columns `ScriptID`, `SoundID`, `SoundType`, `MinVolume`, `MaxVolume`, `Looping`, `DryLevel`, `WetLevel`,
  `StartFromRandomPosition`, `DontPlayMoreThan`, `OnlyTriggerOnUnitRuns`, `PercentChanceOfPlaying`,
  `DontPlayThisSoundEver`, `DontTriggerDuplicates`, `DontTriggerDuplicatesOnUnits`, `Min/MaxTimeMustNotPlayAgain`,
  `IsMusic`, `Min/MaxTimeDelay`, `TaperSoundtrackVolume`, `PitchChangeDown/Up`, `Priority`, the pans, `StartPosition`,
  `EndPosition`, `Channel`, `Min/MaxVelocity`, `DistanceFromListener`, `MinDistance`, `CutoffDistance`) and the
  soundscape tables, for mod and DLC scripts (`cvAudioManager::LoadExtraContentScripts`) (strings 0xA72E8C-0xA73690).
- **At run time [C]:** `FAudioManager::GetAudioTagIndex` (0x908A80, thiscall, `ret 0x10`: tag kind, name, 0, 0) picks
  the kind's table (`AUDIOTAG_*` of `CvEnums.h`: 0 sound id, 1 context, 2 sound type, 3 2D script, 4 3D script, 5
  soundscape, ...), lower-cases the name, hashes it with the EXE's string hash and looks the hash up; -1 and "ERROR:
  GetAudioTagIndex(): Could not find '%s'" when absent. 0x908C40 is the same lookup by a hash already computed (the
  trigger records). The script names in the triggers carry `$(WEAPON)` / `$(TERRAIN)`-style parts that the listener
  resolves through the member's variations (step 1 of section 2); the server resolves them before sending
  (Architect's note 1.3).

## 4. Handles, stop and loops (A2) [C unless marked]

### 4.1 The handle

`Do3DSound` returns the `FSound` it took from the pool; the trigger's handler keeps it only in the unit-loop table
(4.2). Stop paths:
- **`FSound::Stop` 0x90EDE0** (thiscall, no arguments, returns a bool): when the sound is live, logs its name at info
  level, calls `FAudioSystemMiles`' stop through its vtable (+0x58, by sample type and index: `AIL_stop_sample` or
  `AIL_end_sample` / the stream calls), and clears the state bits ("FSound::Stop(): Sound has no shared sound data." when
  it has none).
  **It loses the voice** (ticket 5051, 2026-11-22, [C path, L outcome]): for a 3D sample the stop is `AIL_stop_sample` (a
  pause), bit 0 of +0x18 stays set and nothing on the path gives the voice or the object back; the EXE never uses that
  Miles 3D voice again (196 of 196 in five route S sessions; 64 voices). Stock calls it on a unit sound only when the
  64-slot unit-loop table is full; everything else ends through the fade below. A caller must end a sound through the
  fade, never through `FSound::Stop` (`../05-graphics-composition/unit-combat-server.md` 18.24).
- **The fade 0x90EB90** (thiscall: seconds, 0.0, 0; `ret 0xC`): with a positive time and a volume ramp it sets the
  ramp (`FAudioSystemMiles` vtable +0xD4, Miles `AIL_sample_stage_property` "Ramp To" / "Ramp Time" on the "Volume Ramp
  Filter" opened at start-up) and lets the sound end at the ramp's end; otherwise (0.0 s, or no ramp on the sample) it
  only requests the end (+0x08 = 4, +0x28 = 1, no Miles call) and the manager ends the voice at its next update with
  `AIL_end_sample` and uses it again *(corrected 2026-11-22 by ticket 5051 [C], was "otherwise it stops at once";
  `../05-graphics-composition/unit-combat-server.md` 18.24)*. Live, a 3D unit loop
  given a 1.0 s fade ended at the manager's next update (`AIL_end_sample` 0.6 ms after the call), with no ramp written:
  the 3D samples carry no volume ramp, so for them the fade is an immediate stop; only the 2D ambience beds were
  ramped `[L, section 9]`. The heartbeat's 0.5 s "fade" is therefore an immediate end for unit sounds `[I from the same
  path]`.
- The type-0x16 handler (the StopSound trigger, section 6) stops a unit's sounds through the fade with the heartbeat
  fade length.

### 4.2 Loops: a property of the script, kept alive by a heartbeat

- The loop is decided by the script: `bLooping` / `Looping` (section 3). The 3D play has no loop argument; its three
  trailing ints (-1 from the trigger) set a playback position when not -1 (0x90F040, through `FAudioSystemMiles` +0x6C) `[C
  for the -1 test and the call; I which of the three]`. `FSound::SetLooping` (0x90E850: a flag and a count; no loop or
  count 0 -> Miles count 1, count -1 -> Miles count 0 = loop forever) reaches Miles through `FAudioSystemMiles` vtable
  +0x74 (0x920C90, `SetSoundLooping`, by sample type) `[C]`. Live, every unit sound of three stock melee fights got
  `AIL_set_sample_loop_count(h, 0)` (loop forever) and was ended by the manager `[L, section 9]`.
- **The unit-loop table** of `FAudioGame`: 64 slots of 16 bytes at object +0x6C: the `FSound`, an age in seconds, the
  unit's index, flags (bit 0 used, bit 1 the sound loops (0x90E840), bit 2 the unit was fighting).
  `FAudioGame` copies the three heartbeat parameters from `FAudioManager` at start (0x8DC2D6: +0x40 =
  `fUnitLoopHeartbeatLength`, +0x44 = `fUnitLoopCombatHeartbeatLength`, +0x48 = `fUnitLoopHeartbeatFadeLength`).
  - **Renew instead of start (0x8DB850):** before a unit's looping script starts, a live slot with the same unit and
    the same script has its age set to 0 and its position moved, and no new sound starts.
  - **Record (0x8DB910):** a started sound of a looping unit script takes a free slot; with all 64 taken the new sound
    is stopped at once (`FSound::Stop`).
  - **Age and end (0x8DB660, per frame with the frame time):** each used slot whose sound is still live and has bit 1
    ages by the frame time; at the fighting or the plain heartbeat length it is faded out with the fade length and the
    slot is freed; a slot whose sound has ended is freed.
  - **Stop by unit (0x8DB5B0):** fades out every live slot of a unit (the StopSound trigger's handler, section 6).
- With the install's values (0.07 s / 0.1 s / 0.5 s `[D]`), a unit loop lives only while the clip keeps re-triggering
  it at least every 0.1 s in a fight, and fades over 0.5 s after the last trigger. A looping script started on a path
  that does **not** record it in the table (the handler records only when the script is a unit loop or its flag says
  so; any other caller of the 3D play) has no heartbeat and loops until someone stops it `[C for the condition; I that
  such a path is taken in stock play]`. For 0599 this is the first place to look, with the log of section 5; the
  battle-ambience scripts are such loops (`AS3D_UNIT_<unit>_BAT_AMB_<tier>_<weapon>`, for example 18 `BAT_AMB` and 2 `BATTLE_AMB_VOX` of the
  warrior's 34 looping scripts; the other 14 are runs `[D]`).

### 4.3 What the shell must hold

The shell keeps, per live sound it started, the returned `FSound` pointer and the script index it asked for. The pool
object is reused after its sound ends `[I: the unit-loop table re-checks liveness every frame before touching a slot,
which it would not need if pointers stayed exclusive]`. So before a stop the shell checks that the object is still live
and still carries its script (`FSound` +0xA4's index) `[I]`; a sound that ended by itself needs no stop. Looping
scripts started by the shell are the shell's to stop: there is no heartbeat for them (4.2). This matches the
Architect's design: every sound has an owner, loops only with an owner, and a watchdog (note 1.5, 1.6).

## 5. The instrument: the Miles import-slot log (format 1, for ticket 0599)

`proxy/evidence/0042/4797/mss_log.cpp` (build: `build.bat OUTDIR`, clang-cl x86; not product code). Loaded into a
running game with `tools/harness/native/bin/bg_helper32.exe inject <pid> <dll>`. In `DllMain` it walks the EXE's import
table and replaces, by name, the slots of 15 Miles functions and of `USER32!PeekMessageW` with its own functions (data
writes into the import slots only, D136; nothing in `.text` is touched); each hook logs and then calls the saved
original. It also wraps the EXE's end-of-sample and stream callbacks (registered through the hooked
`AIL_register_EOS_callback` / `AIL_register_stream_callback`) so that the natural end of a sample is logged.

Output: `mss_log.tsv` in `%C5_MSSLOG_DIR%`, else the DLL's folder, appended, flushed every 250 ms. One line per event,
tab-separated:

| Field | Meaning |
|---|---|
| 1 | milliseconds since the DLL loaded (QueryPerformanceCounter) |
| 2 | Windows thread id (the main thread is named once in a `MAIN` line) |
| 3 | event: `start_sample`, `stop_sample`, `end_sample`, `resume_sample`, `set_named_sample_file`, `set_sample_loop_count`, `set_sample_3D_position` (only the first after a new file on that sample), `register_EOS_callback`, `EOS` (the sample ended by itself), `open_stream`, `start_stream`, `pause_stream`, `close_stream`, `set_stream_loop_count`, `register_stream_callback`, `STREAM_END`, `set_sample_stage_property` (writes only: the fades), and the tool's own `START` (process id and the local wall time of field 1's zero), `SLOT` (each hooked slot, its old target), `SLOTS`, `MAIN` (the main thread), `PROTO`, `CMD` (prototype commands `play`, `stop`, `diag` and their results), `STACK` (with `diag_dump_ret` in the local file: the 40 dwords after that return address on the stack, from the `AIL_resume_sample` hook), `MARK` (a label written by the driver through the command file, logged on the main thread: the fight's order, the end of its quiet time) |
| 4.. | `h=<handle>` (the Miles sample or stream handle: samples come from a pool allocated at start-up, so a handle names a voice, not a sound), then the call's own fields: `name=`, `size=`, `crc4k=` (CRC-32 of the first 4 KB of the file image, to name the file offline), `ret=`; `count=` (0 = loop forever); `pos=x,y,z`; `cb=`; `on=`; `stage=`, `name=`, `value=` |
| last | up to six return addresses into the EXE's `.text` found on the stack above the hook (a value counts when the bytes before it are a call): the first is the Miles wrapper, the next ones name the `FAudioSystemMiles` / `FSound` / `FAudioManager` method and its caller. A heuristic: frames without such a value are skipped |

Reading it for 0599 [I, the method]: a sample's life is `set_named_sample_file` (which file) -> `set_sample_3D_position`
-> `set_sample_loop_count` (if looping) -> `start_sample` -> `EOS` (ended by itself) or `stop_sample` / `end_sample`
(stopped) or a `set_sample_stage_property` ramp to 0 followed by the stop (faded). A repeating melee sound shows as a
`start_sample` with `count=0` and no stop or `EOS` long after the fight's `EndCombatSim`, or as repeated starts of the
same `crc4k` at a period; the callers field tells the unit-loop table's path from any other. The file behind a `crc4k`
is found by hashing the install's sound files the same way (`proxy/evidence/0042/4797/map_samples.py INSTALL
mss_log.tsv`, which adds a `file=` field; read from the player's files at run time; nothing committed); `analyze_log.py` then prints one line per sample life (start, end, how it ended, loop count, position, file, callers) beside the Lua combat stamps. The driver of
the live check is `live_4797.py` beside it (claim check, guarded-file backup, launch, inject, scene, fight, prototype,
stop, restore). Checked on the harness's stand-in window (2026-11-20 04:22): the DLL loads through `bg_helper32 inject`,
hooks the stand-in's one matching slot (`PeekMessageW`), finds the main thread and runs a `mark` there; without
`mss_proto.ini` the prototype refuses `play`.

## 6. ASK-1 / premise A3: StopSound rows [D, C]

- **Count [D, 2026-11-20 03:50 EST]:** `proxy/evidence/0042/4797/trigger_census.py` over the instance copy c5h-b
  (build 4390913): 673 `.ftsxml` files in the install (archives under `Resource/` and loose files): 18,737
  `FTimedTriggerSound`, 7,049 `FTimedTriggerEffect`, 1,278 `FTimedTriggerAction`, 603 `FTimedTriggerTransfer`, **0 rows
  of any stop type**, and no file contains `FTimedTriggerStopSound`, `StopSound` or `SoundStop`. The 18 `.ftsxml`
  files in the instance's mods (`Documents\My Games`): 604 Sound, 732 Effect, 107 Action, 14 Transfer, **0 stop**.
  (The Effect and Transfer counts equal `effects-formats.md` 6; the Sound count covers all files, not only the unit
  files the controller reaches.)
- **The EXE's side [C]:** the class `FTimedTriggerStopSound` ("Stops a specific sound when fired") and a listener of
  the App ("SoundStop", "Stops a sound effect when triggered", vtable slot at 0xA3C794, listener 0x5635A0) exist; the
  listener posts a type-**0x16** record (writer 0x6B4FA0, same layout as 0x15) whose handler 0x57D5F0 (registered by
  0x6D9CE0 through 0x88F950, list 0x1A0E4BC) fades out every unit-loop slot of the record's unit. (`crash-load-8e81c3.md`
  4 read 0x5635A0 as "an Action trigger for the UI" `[I]`; corrected here: it is the StopSound listener.)
- **So A3 holds in its first form:** no shipped trigger file carries a StopSound row, so the controller has none to
  emit, and a loop's end must come from its owner (the Architect's OwnerEnd), as in stock it comes from the heartbeat.

## 7. E1 vs E2 [C]

The EXE's Lua event names (the string table around 0xA58800-0xA58C70) hold five audio events: `AudioPlay2DSound`
(registered by 0x6FE710), `AudioVolumeChanged`, `AudioDebugChangeMusic`, `AudioAdvanceCurrentPlaylistTrack`,
`AudioRewindCurrentPlaylistTrack`. None takes a position, a handle or a stop; the Lua debug functions of the App
(`GetSoundInstanceInfo`, `Get3DSoundInstanceChannelInfo`, `GetSoundListenerInfo`, `Begin/EndAudioLogging`,
`GetAudioLog`, `PauseSounds`, `Get/SetSoundRolloffFactor`, the volume knobs) read or tune but do not play. **E1 is
not enough; E2 (section 2's call and section 4's stop) is the entry.** This agrees with the Architect's search of the
mods' Lua.

The debug functions live (W68, ticket 5051, 2026-11-22, `[L]` on build 26577625, unit-combat-server.md 18.24.1 (b) and
(c)): they answer in the **InGame** Lua state (the harness's channel). `BeginAudioLogging()` then
`GetAudioLog().TriggeredSounds` (Sound, Time, Volume, Pan, Filtered, Denied, Unit, UnitMember) logs the EXE's own
trigger path only (its 3D ambience, its units' Fortify and vox sounds): sounds started through `Do3DSound` by the
proxy's executor do not appear in it. `GetSoundInstanceInfo(1, i)` for i = 0, 1, ... until "" lists the live 3D
`FSound` instances (an id, the script name, numbers, a yes/no flag); a sound ended by `FSound::Stop` stays in this list
for the rest of the process, a save load included (it reached 64 and stayed there), so the list counts lost voices
directly. `GetSoundInstanceInfo(0, i)` lists the 2D ones (3-6 in game).

## 8. The entries for epic 0590's build table (named; asked of lead-0590 on thread 0590 #7700, answered #7706)

| Name (lead-0590's form, 0590 #7706) | Kind | Old build (4390913) | What it is | Run-time check before the first call |
|---|---|---|---|---|
| `audio_play3d` | code | 0x8DC7F0 | `FAudioGame` 3D play: thiscall, (script index, context 0, &world position, 1.0, -1, 1.0, 1.0, 1.0, -1, -1, -1) -> `FSound*` or 0, `ret 0x2C`; main thread only | cross-check: its one caller of interest, the type-0x15 handler, calls it at 0x74C82A; it calls `Do3DSound` 0x90BD00 |
| `audio_game_obj` | data | 0x5F54F34 | the global pointer to the `FAudioGame` object (`this` of the play) | the object's vtable pointer equals 0xA99630 (a `vtable` row beside it if 0590 wants one) |
| `audio_sound_stop` | code | 0x90EDE0 | `FSound::Stop`: thiscall, no arguments, returns a bool | a short look-alike: checked by its operands (it pushes the string 0xA9FC38) and by its caller 0x8DB93F in the unit-loop record function |
| `audio_sound_fade` | code | 0x90EB90 | the `FSound` fade: thiscall (seconds, 0.0, 0), `ret 0xC` | checked by its caller 0x8DB6CD in the heartbeat ager and the string 0xA9FD74 it pushes |

How they are added (lead-0590, 0590 #7706): once 0590's stage 2 is on `main`, one row per address in
`exebuild/symbols/<area>.tsv` (name, kind, the old build's VA, consumer, note), the two `gen_table.py` commands of
`exe-build-table.md` section 6 (local tables only, D202), and for each code symbol the cross-check of that file's
section 8. Product code reads them through `VpExeAddr` (`ProxyExe::Addr` in the proxy) and never holds a literal. Not
done by 4797: stage 2 was not on `main` when this was written; it is the first step of the build ticket (4795).

Not an entry: the name -> index lookup goes through the DLL interface `ICvEngineUtility1::GetAudioTagIndex` (slot 127,
`proxy/model/policy-table.tsv` row 335) with `AUDIOTAG_3DSCRIPT`, which the proxy already carries. The prototype of
section 9 calls `FAudioManager::GetAudioTagIndex` (0x908A80, object 0x606BAF0) directly only because it runs without
the proxy.

## 9. The live check [L]

**Run.** 2026-11-20 04:34-05:19 EST on the workstation, test instance c5h-f (F:, build 4390913, stamp 0x546CD0A8
checked, F: read latency 5.4 ms max), claimed by w5-0042 on MC-B's grant (thread 0042 #7728). Stock: the instance's
32-bit DLL `i0ship-26234371-ia` (`3c2f47da...`), mods cp, vp, eui, no 64-bit patch; config.ini `[DisableSystems]` with
only OverlayDebug and ColorKeyEdit set (Combat, Particle, Audio on); Quick Combat off (read back false). Save
`C5H-4797-TINY_0018` (a copy of `C5H-3000-TINY-T0018`, SHA-256 `e337244c...`, Tiny, turn 18). The harness's no-focus
launch (cloaked, frame cap 30, game session muted by the harness), `live_4797.py` steps; the EXE ran relocated at base
0x3F0000 (every address in the log is the VA minus 0x10000). Guarded files backed up by SHA-256 and found equal after
the stop; the front end restored by hash; no dialog at any check; `cli.py stop` rc 0; leftovers clean. Logs and the
event file are in `C:/c5-64bit-work/0042/w5/` (scratch, not committed).

**The instrument.** `mss_log.dll` injected into the running game (`bg_helper32 inject`) hooked all 16 slots by name
(15 Miles, `PeekMessageW`), found the main thread (the one that makes every Miles call) and logged 1,384 sample-file
lines over 37 minutes; `map_samples.py` named every one of them from the install's files (0 unnamed). The first build
read the prototype's globals unrelocated (it took the mapped header's ImageBase, which the loader rewrites to the
actual base) and refused to play; later builds were injected beside it from other folders (the hooks chain; each build
logs to its own folder).

**Three stock melee fights** (a human warrior attacks a barbarian warrior on the next plot; `analyze_log.py` over the
named logs, Lua's `RunCombatSim` / `EndCombatSim` stamps put on the log's clock):

| Fight | Run -> End (s) | 3D sounds that reached Miles | Last `AIL_end_sample` after End |
|---|---|---|---|
| 1 (units 1052 vs 1053) | 110.598 -> 115.031 | 8 lives: `battleambvoxt2` + `clubvsclubt2` (2.66 s), `leavesrunt2` + `warriorrunt2` (1.59 s), `clubvsclubt1` + `battleambvoxt1` (0.19 s), `leavesrunt2` + `warriorrunt2` (0.71 s) | +0.12 s |
| 2 (1054 vs 1055) | 393.335 -> 397.642 | 12 lives, the same kinds (`dirtt*` runs on that plot) | +0.25 s |
| 3 (1056 vs 1057) | 40.677 -> 45.210 (other log) | 10 lives, the same kinds | +0.15 s |

- Every 3D sample was set to Miles loop count 0 (loop forever), started with `AIL_resume_sample` from the 3D play's
  chain (return addresses at VA 0x8DC899 in 0x8DC7F0, 0x90C028 in `Do3DSound`, 0x90FC01 / 0x90FA29 in the `FSound`
  play) and ended by `AIL_end_sample` from the manager's update; no `EOS` (no sample ended by itself). The sounds come
  in pairs at one position (a battle-ambience loop with its voice loop, a run loop with its surface loop). This is the
  heartbeat of 4.2 working: each loop lives while its clip re-triggers it and ends a few tenths of a second after the
  last trigger.
- Only four 3D sample handles were ever used in the session (2A91F5E4, 2A91FD80, 2A92051C, 2A920CB8), and all four
  were busy at once in fights 2 and 3: a fight of more figures meets the voice limit `[I: the number of 3D voices
  allocated at start-up is not read]`.
- The one-shot unit scripts tried with the prototype's `diag` (the script lookup and `Do3DSound`'s play rules 0x908260
  only): `AS3D_UNIT_WARRIOR_ATTACK_VOX_B`, `..._SWORD_SWING`, `..._VICTORY_VOX_B`, `..._VICTORY_VOX_T1` were all refused
  by the rules, the looping `..._BAT_AMB_T1_BLUNT` and `..._RUN_T1` passed. No one-shot unit sound appeared in any of
  the three fights. *Why (2026-11-21, section 12) [C]: the instance's effects slider is 0, and the rules refuse a
  non-looping, non-music script when its sound type's effective volume is at most 0.01; loops pass that test.*
- 0599's repeating melee sound did not occur (three fights, 25 s, 25 s and 10 s of quiet after each).
- The 2D ambience bed (`DeepOceanBed.mp3`, a 2D script started by the soundscape, Miles loop count 0) restarted every
  2.0 s with a volume ramp from 0 to 1 over 1 s, and was faded and ended by the manager each time; not a fight sound.

**The trigger's own arguments**, read from the stack in the hook of `AIL_resume_sample` (the dwords after the return
address 0x8DC899, i.e. `Do3DSound`'s arguments, then 0x8DC7F0's after its return address 0x74C82F): section 2 step 4.
That dump is what found the prototype's error (1.0 where the trigger passes -1.0).

**The prototype** (commands from the driver's file, run on the main thread at the top of a frame from the
`PeekMessageW` hook; the name to index through `GetAudioTagIndex`, the call through `audio_play3d`, the stop through
`audio_sound_stop`):

| Time (EST) | Command | Result in the Miles log |
|---|---|---|
| 05:12:27 | `play AS3D_UNIT_WARRIOR_BAT_AMB_T1_BLUNT` at (-1190.69, 12.29, 387.59) (axes in the wrong order) | started: `clubvsclubt1.mp3`, loop count 0, `AIL_resume_sample` from VA 0x8DC899; returned `FSound` FDCF5C00 |
| 05:12:59 | `stop 0` | `AIL_stop_sample` from `FSound::Stop` (VA 0x90EE78); `FSound::Stop` returned 1. The loop had played 32 s: **no heartbeat ends a loop started outside the trigger path** |
| 05:14:36 | `play AS3D_UNIT_WARRIOR_BAT_AMB_T1_BLUNT` at the world point of plot (11,22) from `HexToWorld` (-1056.00, 221.74, 18.51) | started; Miles position (-1056.00, 18.51, 221.74): the call takes (x, y, z) with z up |
| 05:14:40 | `stop 1` | `AIL_stop_sample` 3.93 s after the start |
| 05:15:58 | `play AS3D_UNIT_WARRIOR_BAT_AMB_T2_BLUNT`, then `stop 2 1.0` (fade 1 s) after 2.9 s | started; the fade ended it at once (`AIL_end_sample` at the next update, no ramp) |
| 05:16:07 | `play AS3D_UNIT_WARRIOR_SWORD_SWING` | refused by the play rules: returned 0, no Miles call |
| earlier, 04:45-05:09 | five `play` calls with 1.0 in place of -1.0 | all returned 0, no Miles call (the error above) |

The game session's peak meter (`tools/harness/audio.py meter`) read 0 throughout, also for the stock ambience, so it
proves nothing about audibility here; the Miles log is the evidence that the sound was started and stopped.

**What it decides for the build ticket (4795).** E2 as in section 8: the shell calls `audio_play3d` with the script
index from `GetAudioTagIndex` (kind 4) and the plot's world point in `HexToWorld`'s axes, passing -1.0 / -1 for every
"use the script's value" argument exactly as above, on the main thread; it keeps the returned `FSound` per owner and
ends it with `audio_sound_stop` (the fade gives nothing more for 3D sounds). *Corrected 2026-11-22 by ticket 5051: `audio_sound_stop` loses the Miles voice for the rest of the process (4.1); the executor ends sounds through the fade with 0.0 s since 5051.* Every looping script the shell starts is
the shell's to stop: the EXE's heartbeat does not see it (shown live: 32 s until stopped). Scripts that the play rules
refuse return 0, which the shell must treat as "not started", not as an error. Four 3D voices are shared with the EXE's
own sounds (the walk loops while the EXE's figures walk, 1.6 of the Architect's note).

## 10. Not verified

- Every `[I]` above; the exact meaning of the 3D play's fourth to eleventh arguments beyond the values the trigger
  passes (live: -1.0 / -1 work, 1.0 in the float places makes the call return 0); which of the three trailing ints sets a
  playback position.
- The pool reuse of `FSound` objects (4.3) and whether a pointer to an ended sound can be stopped harmlessly (the
  prototype's stale-handle test did not run: the one-shot it needed was refused by the play rules).
- ~~Why the play rules refuse the one-shot unit scripts in this configuration, and whether stock plays any one-shot unit
  sound at all~~: answered 2026-11-21 by section 12 [C]: the volume knob rule with the instances' sliders at 0; stock
  on an instance plays none, stock with the effects slider above 0 passes that rule. Still open: the number of 3D voices,
  and a Miles log of stock and route S with the slider above 0 (section 12.4).
- Whether the type-0x15 handler's flag that records non-looping sounds is ever set in stock play.
- The thread of the Miles mixer and of the end-of-sample callbacks (the log names them).
- What 0599's repeating melee sound is: section 4.2 names the first suspect only (section 11: the camera-variant
  reproduction attempt on stock; 11.1, 2026-11-23: not reproduced on the product path either, where route S removes
  the stock form of 11).

## 11. Ticket 0599: reproduction attempt on stock with the camera moved (W23, 2026-11-20)

Ticket 0599, the owner's answer of 2026-11-20 11:14 [reworded for privacy]: the fault was seen mostly with swordsmen early in the game, possibly
while panning or with the camera moving away once combat began. 4797's three fights (section 9) and 4771's S2 (8 fights) were watched
with a still camera. Suspect (b) of the Architect's note 1.7 (a StopSound trigger never reached) is already out: no
shipped trigger file has a StopSound row (section 6). Suspect (a) is the unit-loop heartbeat of 4.2.

**Method.** Driver `proxy/evidence/0042/0599/live_0599.py` (reuses `../4797/live_4797.py` for check, prep, launch,
inject, stop, restore; the instrument is section 5's `mss_log.dll`, logging only, no `mss_proto.ini`). Scene: Iron
Working granted, human swordsmen next to barbarian swordsmen (`UNIT_SWORDSMAN` / `UNIT_BARBARIAN_SWORDSMAN`) near the
capital, area made visible, Quick Combat off. Camera variants per fight: `still` (baseline), `jump` (`UI.LookAt` a far
plot DELAY s after the order), `pan` (the arrow-key camera events `SerialEventCameraStartMovingRight` /
`...Stop...` for 2 s), `select` (another unit selected and looked at: a unit cycle), `offscreen` (camera away before
the order), `endturn` (a forced end of turn DELAY s after the order), and `aiturn` (barbarian swordsmen placed next to
damaged human units, camera far, forced end of turn: the barbarians attack in the AI turn). After 20 s of quiet the
camera is put back on the fight's plot for 10 s (a loop held while off screen would show then). A repeat shows in the
Miles log as a 3D `start_sample`/`resume_sample` with no end long after `EndCombatSim`, or as repeated starts of one
file after it (section 5's reading).

**Run.** 2026-11-20 from 12:55 EST on the workstation, test instance c5h-c (C:, build 4390913, stamp 0x546CD0A8
checked), claimed by w23-0042 on MC-B's grant (thread 0042, 12:45). Stock: the current pin's 32-bit DLL
`i0ship-e96457fd-ia` (Release-5.4.8-49-ge96457fd51) put in for the run by `provision.py set-dll` and taken out after
(`--previous`), mods cp, vp, eui, no 64-bit patch; config.ini `[DisableSystems]` with only OverlayDebug and ColorKeyEdit
set (Combat, Particle, Audio on). Save `C5H-0599-TINY_0018` (a copy of `C5H-3000-TINY-T0018`, SHA-256 `e337244c...`,
Tiny, Spain, turn 18). The harness's no-focus launch (cloaked, frame cap 30); in game 12:57, `mss_log.dll` injected
13:05 (16 of 16 slots), fights 13:06-13:43, `cli.py stop` rc 0 at 13:50, no dialog at any check, the DLL put back
(`e589306e...`), the 14 guarded files equal (8) or absent as before (6) by hash, front end restored, leftovers clean,
c5h-c released 13:55. Logs in `C:/c5-64bit-work/0042/w23/` (scratch, not committed): `bin/mss_log.tsv`,
`mss_log.named.tsv`, `events.jsonl`, `lives.txt` (`post.sh`: `map_samples.py` then `analyze_log.py`), `overrun.py`
(each sample's end against the combats).

**Fights [L]** (a human swordsman attacks a barbarian swordsman on the next plot, all at full health; times on the
Miles log's clock, Lua's `RunCombatSim` / `EndCombatSim` stamps put on it; "camera" is the moment of the camera step;
"last end" is the last 3D sample's `AIL_end_sample` of that fight against `EndCombatSim`):

| # | Camera variant | Run -> End (s) | 3D sample lives in the fight | Last end vs End | After End |
|---|---|---|---|---|---|
| 1 | still | 3.97 | 6 (vox + sword-vs-sword pair, run + surface pairs) | +0.03 s | nothing in 16 s |
| 2 | jump away 0.5 s after the order | **12.07** | 0 (the camera left before the first trigger) | - | nothing; camera back 9.1 s after End: nothing |
| 3 | pan right (arrow-key camera events) 0.5 s after, 2 s | **12.07** | 4, all ended 1.3 s after the pan began | -10.1 s | camera back 11.3 s after End: `battleambvoxt1` + `battleambvoxt2` start again, 0.73 s, then end |
| 4 | select another unit, look at it, 0.5 s after | 3.83 | 14 | +0.29 s | nothing |
| 5 | camera away before the order | 4.70 | 9 (the attacker's selection brought the camera back `[I]`) | +0.26 s | nothing |
| 6 | jump away 2.0 s after | **12.03** | 5, ended at the jump (+0.33 s) | -9.7 s | camera back 10.8 s after End: `battleambvoxt2` 0.93 s |
| 7 | pan 1.5 s after | **12.07** | 5, ended 1.4 s after the pan began | -9.1 s | camera back 12.2 s after End: `battleambvoxt1` 0.10 s, `battleambvoxt2` 0.17 s |
| 8 | select another unit 2.0 s after | 3.97 | 5 | -0.77 s | nothing |
| 9 | jump away 0.5 s after, back after 2 s | 6.37 | 12, all from the return on (run, fight, run again) | +0.26 s | nothing |
| 10 | jump away 0.5 s after, back after 5 s | **12.07** | 18 from the return on: run, fight, run, fight cycles until End | +0.06 s | nothing |
| 11 | jump away 1.0 s after, back after 8 s | **12.04** | 2 before the jump, 10 from the return on | +0.27 s | nothing |
| 12 | jump away 2.5 s after, back after 1 s | 5.63 | 14 | +0.26 s | nothing |
| 13 | jump away 0.1 s after | **12.07** | 0 | - | camera back 8.8 s after End: nothing |

What the 13 fights show [L unless marked]:
- **No sound outlived its fight.** In every fight every 3D sample was a Miles loop (count 0) started by the 3D play
  and ended by the manager's `AIL_end_sample`, at the latest 0.29 s after `EndCombatSim`; no `EOS`, no sample left
  open, no start of a fight's file after its End except the case below. 0599's fault (a sound "over and over long
  after the combat") did **not** reproduce.
- **A fight the camera leaves runs to the EXE's 12 s limit** (`../05-graphics-composition/combat-choreography.md` 1
  item 4): 7 of 7 fights where the camera left and stayed away (or came back late) ended 12.03-12.07 s after
  `RunCombatSim` instead of 3.8-6.4 s; the damage messages wait behind it (`SerialEventUnitSetDamage` 0.03 s after
  End). The figures do not play their choreography while off screen `[I]`, so nothing ends the combat but the limit.
  *(2026-11-21, ticket 4737: the handler's test of section 2 step 3 is a tier test, not a visibility test (section
  13); the silence off screen comes from the figures not being stepped, `../05-graphics-composition/unit-controller.md`
  18, not from the handler `[I]`. Replaced: "the same visibility test that keeps their sounds from starting".)* This is new: 0557's 25 combats
  (`community-melee-combat-stall.md`) were all watched with the camera on them.
- **While off screen the fight is silent** (the figures are not stepped, so no trigger fires `[I]`; *was "the
  handler's visibility test, section 2 step 3": that test is the tier test, section 13, corrected 2026-11-21*): the unit loops end at
  the next heartbeat after the camera leaves (fights 3, 6, 7) and none starts while it is away (fights 2, 13).
- **Coming back to a fight that is still running** replays its choreography from where the figures stood: approach
  runs, sword-vs-sword and battle vox loops in cycles (fight 10: 18 sample lives in 5.8 s) until the 12 s limit, then
  everything ends with End. To a player this is a melee sound that goes on for up to 12 s after the attack began.
- **Coming back after End** to a fight that had started its sounds before the camera left gives one short restart of
  the two units' battle-ambience vox loops (files `battleambvoxt1.mp3` / `battleambvoxt2.mp3`, 0.1-0.9 s, then ended
  by the heartbeat), 10.8-12.2 s after End: fights 3, 6, 7, three of three; not when the fight had made no sound
  before (2, 13) `[I: the figures keep a fighting pose until seen again and play its clip once]`. These are the only
  five 3D samples of the whole run that ended outside a combat more than 0.28 s after an `EndCombatSim`.

**More combats [L]** (same session):
- Fights 14 and 15 (the end-of-turn variant; the end of turn was refused, see below, so the camera stayed): 4.00 s
  each, last end +0.15 s and +0.05 s.
- **The AI turn** (turn 18 -> 19): four barbarian swordsmen put next to four human units (damage 40), the camera on a
  far plot, a forced end of turn. 15 combats ran in the AI turn, all with barbarian attackers (swordsmen and others), on
  human swordsmen and on units of players 1 and 2 (spearmen among them), Run -> End 2.93-6.00 s; every one had its sounds (the
  game shows a watched combat outside the human's turn), and every 3D sample ended at most 0.28 s after its End
  (the last 0.23 s after the last End); nothing played on into turn 19.
- Fights 16 and 17 with the defender killed (damage 90 first): still camera 4.77 s, last end +0.25 s; camera away
  0.5 s after the order and back 5 s later: 12.07 s (the limit), only a run pair on the return, nothing after End.

**Totals:** 32 combats (17 human attacks under the camera variants, 15 AI-turn attacks), 318 3D sample lives: every
life was a looping script ended by the audio manager; no sample outlived its combat by more than 0.28 s except the five
short vox restarts on the camera's return. **0599's repeating melee sound was not reproduced on stock** `[L]`. Suspect
(a) (a heartbeat-kept loop never cleared) did not show: every unit loop ended within one heartbeat of its last trigger,
also when the fight hit the 12 s limit, when its figures were off screen, and when the defender died. Suspect (b) is
ruled out by section 6.

**What stays open and where to look next** `[I]`:
- What the owner hears may be the 12-s case seen from the player's side: a fight the camera left and came back to plays its
  approach-and-strike loops again until 12 s after the attack (fight 10: 5.8 s of cycling sounds), long after the
  player saw it start. That is stock's own behaviour; under route S it cannot occur (the server owns the fight's clock,
  the Architect's note 1.7).
- The product path: **run 2026-11-23, section 11.1** (W105): not reproduced on route S, no fight at the 12 s limit, no
  replay on the camera's return. *(Replaced 2026-11-23: "The product path today (D147 ...) was not tried here", with two
  guesses for what it would do; D147's EXE-paced form is no longer what main ships, route S is.)*
- The end-of-turn camera jump was not run as planned: the save's turn 18 had an `ENDTURN_BLOCKING_PRODUCTION`
  ("Madrid is ready for a new construction project", notification 12) that a queued Worker, a dismissal of all 22
  notifications and `turns.py end` did not clear (the same stuck block as `community-melee-combat-stall.md` 3.2 on
  another save). A direct `CONTROL_FORCEENDTURN` did not end the turn within 150 s, but turn 19 came about 5 min later,
  right after the driver's popup-closing step (`UIManager:DequeuePopup` over the list of `live_4797.py`) `[I: a hidden
  popup held the turn]`. The AI turn's combats above are the end-of-turn camera case in effect.
- `live_4797.py restore` returns 6 although every guarded file is back: its check counts only the statuses
  ok/same/match, while `backup.verify` reports `equal` and `absent` (8 and 6 here) `[L]`.

### 11.1 The same reproduction on the product path: route S as main ships it (W105, 2026-11-23)

**Verdict `[L]`: 0599's repeating melee sound did not reproduce on route S in 30 fights, and the stock form W23 found
(a fight the camera leaves runs to the EXE's 12 s limit and replays its loops when the camera comes back) does not
occur on route S.** No fight came near the 12 s limit, no loop of a fight was alive 3 s after its End, and no sound of a
fight started after its End when the camera came back. The cause W23 named for stock (11 above) is in the EXE's own
fight playback, which route S does not run; nothing in route S needed a fix for 0599. This is the section to read for
0599 on the product path (`../05-graphics-composition/unit-combat-server.md` 18 has the route S fight timing work).

**Setup.** Workstation, c5h-c (C:, build 4390913 by the build registry, stamp 0x546CD0A8), MC-B's grant #11862. Built
from origin/main def1c1444 through quietlock, no LTO (`proxy/evidence/0042/0599/w105/scripts/build_all_w105.sh`,
`mklayout_w105.sh`): server.exe `91a95108`, x64 DLL `b84aa3e9`, proxy `35cfded1`, composite `348df4ba`; the Miles
logger built from `../../proxy/evidence/0042/4797/mss_log.cpp` (`6f339d72`). One launch 15:54-16:12 EST of
`server/evidence/0042/4779/run_4779.py` session **S35**, arm **p** (route S as main ships it: ServerUnits 1, no TEST key;
route S ARMED read back from the logs), `--miles`; save `C5H-4779-TINY_0018` (a copy of `C5H-3000-TINY-T0018`,
`e337244c...`, W23's save), Quick Combat off and the Effects volume knob 0 -> 1, each read back. Stop by `cli.py stop`
(0700's wait), restore by SHA-256 ok, `provision verify` rc 0, no box, no dump; c5h-c released 16:20.

**The cases** (W23's driver re-done as `run_4779.py` cases, the same scene: a human Swordsman attacks a barbarian
Swordsman on the next plot near the capital; W23's fight number in brackets): `art_still` (1), `art_jump` 0.5 s (2),
`art_jump2` 2.0 s (6), `art_jump01` 0.1 s (13), `art_pan` 0.5 s (3), `art_pan15` 1.5 s (7), `art_select` 0.5 s (4),
`art_select2` 2.0 s (8), `art_offscreen` (5), `art_jumpback1` away 2.5 s, back after 1 s (12), `art_jumpback2` away 0.5 s,
back after 2 s (9), `art_jumpback5` 0.5 / 5 s (10), `art_jumpback8` 1.0 / 8 s (11), `art_kill_still` (16),
`art_kill_jumpback5` (17); then `defence` (AI turn, camera on the attacked pairs) and `defence_far` (AI turn with the
camera far, back on the first pair after it: W23's AI turn). The jump cases look back 20 s after the order (after End
here, since no fight lasted that long) and record 10 s more. The end of turn ended normally on this save (two AI turns,
turn 18 -> 20): W23's stuck end of turn did not recur.

**Per fight [L]** (`proxy/evidence/0042/0599/w105/S35/table_S35.txt`, `scripts/table_0599_w105.py`: 3D sample lives
within 250 world units of the fight's centre, terrain ambience by file name counted apart; times on the wall clock via
the probe's Lua sync; "away" = the camera step after `RunCombatSim`, "back" = the return against `EndCombatSim`):

| Case (W23 #) | Run -> End s, route S (stock W23) | Away s after Run | Back s after End | 3D lives (loops) | Last end vs End | After End at the fight |
|---|---|---|---|---|---|---|
| art_still (1) | 4.10 (3.97) | - | - | 32 (4) | +0.55 | nothing |
| art_jump (2) | 4.27 (**12.07**) | 0.49 | 16.3 | 37 (6) | +0.50 | nothing (stock: nothing) |
| art_jump2 (6) | 3.63 (**12.03**) | 2.03 | 18.6 | 30 (4) | +1.15 | nothing (stock: battle vox restart 0.93 s on return) |
| art_jump01 (13) | 4.87 (**12.07**) | 0.10 | 15.4 | 37 (6) | -0.02 | nothing |
| art_pan (3) | 4.07 (**12.07**) | 0.50 | 18.6 | 25 (4) | +0.70 | nothing (stock: two battle vox restarts on return) |
| art_pan15 (7) | 3.90 (**12.07**) | 1.50 | 19.9 | 31 (6) | +0.62 | nothing (stock: two restarts) |
| art_select (4) | 4.43 (3.83) | 0.58 | 16.6 | 36 (6) | +0.35 | nothing |
| art_select2 (8) | 4.00 (3.97) | 2.00 | 18.1 | 28 (4) | +0.52 | nothing |
| art_offscreen (5) | 3.30 (4.70) | far before | 16.8 | 34 (4) | +1.38 | nothing |
| art_jumpback1 (12) | 3.83 (5.63) | 2.50 | -0.22 (back before End) | 32 (4) | +1.04 | nothing |
| art_jumpback2 (9) | 3.87 (6.37) | 0.50 | -1.23 | 31 (4) | +0.69 | nothing |
| art_jumpback5 (10) | 3.43 (**12.07**) | 0.51 | 2.45 | 30 (4) | +1.03 | nothing (stock: 18 lives of replay cycles until the limit) |
| art_jumpback8 (11) | 3.67 (**12.04**) | 1.00 | 5.48 | 35 (4) | +0.76 | nothing |
| art_kill_still (16) | 6.10 (4.77) | - | - | 47 (6) | +0.37 | nothing |
| art_kill_jumpback5 (17) | 4.77 (**12.07**) | 0.50 | 0.85 | 22 (6) | +0.49 | nothing |
| defence, 6 AI-turn fights | 2.49-5.81 (2.93-6.00, 15 fights) | camera on | - | 26-47 (2-6) | -0.02 to +2.87 | fortify vox and sword swings 1.0 s and 22.6 s after the last fight's End: the units' fortify clips (one-shots, 0.2-0.6 s), not the fight's |
| defence_far, 9 AI-turn fights | 2.18-7.43 | far all turn | 3.9-45.0 | 23-75 (2-6) | +0.13 to +2.49 | nothing at the return; after the last fight a fortify vox and two animal calls (snort, moo), one-shots |

What the 30 fights show [L]:
- **No fight ran to the EXE's 12 s limit** (longest 7.43 s, an AI-turn fight; the 15 human attacks 3.30-6.10 s). On
  stock 9 of W23's 17 human attacks hit it, every one where the camera left and did not come back in time. Route S's
  fight clock does not depend on what the camera sees: a fight the camera left ends on its own schedule (the hold
  dropped by OwnerEnd 30 of 30, 0 by the watchdog, 0 at a limit).
- **No replay on the camera's return.** In the four cases with the camera back while the fight still ran
  (`art_jumpback1`, `art_jumpback2`, `art_kill_jumpback5` returns before or within 1 s of End, `art_jumpback5` 2.45 s
  after) and in the eleven returns after End, no 3D sample of the fight started after its End. W23's stock run had the
  return replay (fight 10: run/strike loops cycling to the limit) and the battle-vox restarts of 0.1-0.9 s (fights 3, 6,
  7); neither showed here.
- **Loops are short and all ended.** The whole launch has 1,683 sample lives, 1,460 of them 3D; 140 3D loops, the
  longest 2.47 s (a run loop, `swordsmanrunt2` / `leavesrunt2`), every one ended by `AIL_end_sample`; none open at the
  log's end but two 2D terrain beds and two coast-wave one-shots. Outside every fight's window (Run - 0.5 s to End +
  0.5 s) 127 non-ambient 3D samples started, none a loop: fortify vox and fortify foley (`fortifyvox*`, `fortify`,
  `staff*`), animals (`sheepbaa`, `elephantvox`, `snort`, `moo`, `pigoinksqueal`), footsteps in forest, three sword swings
  with the fortify vox at the AI turn's end; no flesh, clash or battle-vox file.
- Last ends of a fight's sounds fall at -0.02 to +2.87 s after End (stock W23: +0.03 to +0.29 s): route S lets one-shots
  ring out by themselves (4734's change, `server/evidence/0042/4779/miles_4779.py`). The late ones are one-shots, never
  loops: the charge vox `runchrgvoxt2-*` (+2.2 to +2.9 s, AI-turn fights), fortify vox and foley, victory vox and body
  falls (+0.8 to +1.7 s).

Not run: the human-input form of the case (`art_hi`: mouse and keys) and other unit types; W23's stock numbers are from
a different day's DLL pin (i0ship-e96457fd-ia) with the same save, so the stock column is W23's, not a same-launch pair.
Raw logs (local only, they carry EXE return addresses, D83): `F:/c5-64bit-work/0042/w105/miles-S35-w105/mss_log.tsv`
sha256 `383fd453ea1bba9953881720028fb7f69c45680a2ddbb25baf7f23e7dbe2a6db` and its named copy beside it.

## 12. The play rules in full, and why the test instances start no one-shot unit sound (ticket 4734, W37, 2026-11-21)

Written 2026-11-21 from 11:17 EST by w37-0042 (team-0042, account B), branch `w37-4734`, offline. `[C]` read by hand
with llvm-objdump in the analysis copy of the old build (PE stamp 0x546CD0A8 checked before reading), written here as
behaviour (D83); `[D]` read from the files of the test instance copies at run time (counts and names only);
`[L]` the recorded runs named; `[I]` inferred.

### 12.1 The rules (`FAudioManager` 0x908260, thiscall, (script data, is-3D byte), returns a bool; `ret 8`) [C]

`Do3DSound` calls it with the is-3D byte 1, right after the script lookup and before it takes an `FSound` from the
pool (section 2 step 4). In order, a script is refused (returns 0) when:

1. the audio system's 3D (or 2D) side is not up (a field of the `FAudioSystemMiles` object at manager +0x9C);
2. a manager counter (+0xA58) is above twice another (+0xDC) (it logs three strings first) `[C for the test; I what
   they count]`;
3. the script data is missing;
4. the script is marked music (`bIsMusic`, flag 0x04) and a music-side test says no;
5. **the script's sound type's volume knob is disabled ("INFO: FAudioManager::DoSound(): Soundtype disabled due to
   volume knob being disabled."), or the knob's effective volume is at most 0.01 and the script is neither looping
   (`bLooping`, flag 0x10) nor music (flag 0x04) ("... Soundtype disabled due to volume knob being turned all the way
   down.")**. The effective volume is the knob's own value times its parent's, recursively, clamped to 0..1;
6. `bDontPlay` (flag 0x40) is set or `iMaxVolume` is 0 ("... marked as DONT PLAY in XML, or zero max volume.");
7. `iPercentChanceOfPlaying` (byte +0x1C, 100 when absent) loses its roll ("... percent chance of playing.");
8. the sound define's instance record (one per `SoundID`, kept apart for 2D and 3D: a count of playing instances and
   a "not again before" time) says no: when the time is set, any playing instance refuses, and so does a time still
   in the future; the time is set when the last instance of a define with `iMaxTimeMustNotPlayAgain` ends (now plus a
   random time between the min and max);
9. the playing count reaches the cap: `iDontPlayMoreThan` (byte +0x1D) when set and not above the global cap, else the
   global `iMaxNumSimultaneousSameSounds` (`AudioParams.xml`: **10** `[D]`). The count is per `SoundID`, so every
   unit's `ATTACK_VOX_B` shares one count. Rules 8 and 9 log nothing.

The script data fields, from the XML reader (0x916400 onwards, the tag strings pushed beside each store) [C]: +0x0C the
sound type (`SoundType`), +0x0D `iMinVolume`, +0x0E `iMaxVolume`, +0x1C `iPercentChanceOfPlaying`, +0x1D
`iDontPlayMoreThan`, +0x1E flags: 0x01 `bDontTriggerDuplicates`, 0x02 `bDontTriggerDuplicatesOnUnits`, 0x04
`bIsMusic`, 0x08 `bOnlyTriggerOnUnitRuns`, 0x10 `bLooping`, 0x40 `bDontPlay`, 0x80 `bStartFromRandomPosition`.
After the rules, `Do3DSound` still refuses a sound beyond its cut-off distance (0x907230, section 2 step 4) and when
the 3D pool has no free `FSound`.

### 12.2 The knobs and the test instances' sliders [D]

- `AudioParams.xml` `SoundTypes`: `GAME_SFX` ("most unit sounds") and `GAME_INTERFACE` are children of
  `USER_VOLUME_SFX`, the knob of the options screen's effects slider; `GAME_MUSIC*` of `USER_VOLUME_MUSIC`, the speech
  types of `USER_VOLUME_SPEECH`, `GAME_AMBIENCE` of `USER_VOLUME_AMBIENCE`.
- The unit 3D scripts (`AS3D_UNIT_*`, 14,079 rows in 233 `*3DScripts.xml` files of c5h-f's install): 14,062
  `GAME_SFX`, 17 `GAME_INTERFACE`.
- **Every test instance's `UserSettings.ini` has `Music.Volume = 0`, `Effects.Volume = 0`, `Ambience.Volume = 0`,
  `Speech.Volume = 0`** (read 2026-11-21 11:25 EST on c5h-a, c5h-b, c5h-c, c5h-d, c5h-f, c5h-new-a; the provisioning
  writes it, `../06-tooling-and-workflows/silent-start.md` 1 and `tools/instances/tests/test_provision.py`).
  *Corrected 2026-12-12 (ticket 5523): not every instance: the VP 5.5.1 copies c5h-551-a and c5h-551-b have
  `Music.Volume = 97`, `Effects`, `Ambience` and `Speech` 100 (read 09:30 EST); c5h-a still has all four 0. Replaced:
  "every test instance".* The
  harness's own mute (`tools/harness/audio.py`, the Windows session's `SetMute`) is separate and does not touch the
  game's knobs.

### 12.3 What it explains [C for the rule, L for the counts named]

On a test instance every unit script that does not loop is refused at rule 5, before any voice is taken, and every
looping one passes (at volume 0). That accounts for every observation so far:
- 4797's prototype (section 9): the one-shots `ATTACK_VOX_B`, `SWORD_SWING`, `VICTORY_VOX_B`, `VICTORY_VOX_T1` refused
  by the rules, the loops `BAT_AMB_T1_BLUNT` and `RUN_T1` passed; the 2D ambience bed (looping, `GAME_AMBIENCE` at 0)
  started every 2 s.
- Stock on the instances (sections 9 and 11, c5h-f and c5h-c, both sliders 0): 318 3D sample lives in 32 combats,
  every one a loop, no one-shot: **stock meets the same rule**, at the same place in `Do3DSound`.
- 4723's smoke (`../05-graphics-composition/unit-combat-server.md` 10.6, c5h-a): two loops played, the one-shot
  refused; the same on build 26577625 (c5h-new-a, 10.5).
- W24's route S runs on c5h-b (`unit-combat-server.md` 10.7): played 44 = stopped by their SoundStop 44 (all loops),
  refused 2846 (the one-shots and a few loops).
- The sound executor calls the 3D play with the same eleven arguments as the Sound trigger's handler (section 2
  step 4; `proxy_sound_exec.cpp` `CallPlay`) [C]: no argument, flag, 2D/3D choice or listener state differs. The
  visibility test and the unit-loop table are the handler's, before the call (section 2 step 3).

So the one-shot refusals measured so far are a property of the test instances' settings, not of route S. A player
whose effects slider is above 0.01 (the game's default is not read here) passes rule 5 on both sides; whether the
other rules (8, 9, the cut-off, the voices) then treat route S's starts like stock's is 12.4's open question.

Census of the unit scripts by kind (`server/evidence/0042/4734/script_kinds.py <install>`, 2026-11-21 on c5h-f; the
kinds are classes by name suffix `[I]`; looping includes music, none here) [D]:

| Kind (by name) | Rows | Looping | One-shot |
|---|---|---|---|
| victory vox | 275 | 0 | 275 |
| death vox | 101 | 0 | 101 |
| attack vox | 103 | 0 | 103 |
| battle-ambience vox (`BAT_AMB_VOX`, `BATTLE_AMB_VOX`) | 172 | 172 | 0 |
| battle ambience, weapon against weapon (`BAT_AMB_*`) | 1,591 | 1,530 | 61 |
| weapon swing | 209 | 0 | 209 |
| impact / hit | 3,228 | 15 | 3,213 |
| fire / shot / launch | 1,139 | 103 | 1,036 |
| death / fall | 1,119 | 14 | 1,105 |
| run / walk / move | 2,722 | 1,139 | 1,583 |
| charge / attack (other) | 5 | 0 | 5 |
| other vox | 272 | 0 | 272 |
| other | 3,143 | 38 | 3,105 |
| all | 14,079 | 3,011 | 11,068 |

Of the one-shots, none has `bDontPlay`, 161 have `iMaxVolume` 0, 253 a chance below 100, 1,854 an
`iDontPlayMoreThan`. Everything a fight voices (attack, victory and death cries, swings, hits, shots) is a one-shot;
the loops are the weapon-against-weapon beds, the battle vox beds and the runs.

### 12.4 Open (2026-11-21)

- ~~A Miles log of the same fights on stock and under route S with the effects slider above 0~~: run 2026-11-21
  11:39-11:57 EST on c5h-c (`../05-graphics-composition/unit-combat-server.md` 10.8) [L]: with the knob raised at run
  time (`SetVolumeKnobValue(USER_VOLUME_SFX, 1)`) the executor's refusals fell from 98.5 % to 18 % (748 of 912 played),
  and route S started about as many one-shots per shown fight as stock (549 / 483 placed, 686 / 713 in the window);
  the gaps are run / surface loops and the 3 s ring-out. Melee and air on the Tiny save (12:15-12:37, 10.9) [L]: route S
  voices every melee fight and nothing outlives one by more than 1.9 s on either side, but starts 2-5 times more
  one-shots than stock (per-figure footsteps, arrow pulls, swings), 36 % of its starts refused. ~~Still open: why
  stock's Sound-trigger path starts fewer per-figure one-shots~~: answered 2026-11-21 by section 13 (ticket 4737): the
  handler's tier test, which route S does not apply, plus route S's extra 1600 / 1280 entries. Still open: which rule
  refuses route S's surplus (rule 9's count of 10 is met by the 10 simultaneous `FORTIFY_VOX` starts, section 13.3;
  the cut-off and the voices are not read).
- The de-duplication flags (`bDontTriggerDuplicates` 0x01, `bDontTriggerDuplicatesOnUnits` 0x02) are tested only in
  the App's database loader (0x409F1E, 0x40A499), not in the play rules or `Do3DSound` `[C]`; which part honours them
  at play time is not read.
- The options screen's default for every knob is 1.0 (`OptionsMenu.lua`'s defaults button sets each knob to 1)
  `[D]`; the ini keys map to the knobs `Music.Volume` -> `USER_VOLUME_MUSIC`, `Effects.Volume` -> `USER_VOLUME_SFX`,
  `Ambience.Volume` -> `USER_VOLUME_AMBIENCE`, `Speech.Volume` -> `USER_VOLUME_SPEECH` (the pairs pushed together at
  0x4B4FDA-0x4B5023) `[C]`. A default player passes rule 5. *(Replaced 2026-11-21: "the game's default effects volume
  for a new player is not read".)*
- Rule 2's counters and rule 4's music test are named only by their tests.

## 13. The tier test: why stock starts fewer per-figure one-shots than route S (ticket 4737, W39, 2026-11-21)

Written 2026-11-21 from 12:52 EST by w39-0042 (team-0042, account B), branch `w39-4737`, offline (no instance). `[C]`
read by hand with llvm-objdump in the analysis copy of the old build (PE stamp 0x546CD0A8 checked before reading),
written as behaviour (D83); `[D]` read from c5h-f's install and VP's database copy at run time (names, attribute values
and counts only; nothing copied into git); `[L]` W37's recorded Tiny pair (`../05-graphics-composition/unit-combat-server.md`
10.9, logs `F:/c5-64bit-work/0042/w37/tiny2/`, read only). The route S side and the proposal:
`../05-graphics-composition/unit-combat-server.md` 10.10.

### 13.1 The rule [C]

- **The trigger's tier.** Every timed trigger of the `.ftsxml` files carries a `tier` attribute. The Sound trigger's
  reader (0x8E7670; beside the strings "Plays a sound when fired", `event`, `ec`, `track`, `tier`) stores it as a signed
  byte at trigger +0x1C, **-1 when absent**. The Effect, Action and Transfer readers read a `tier` the same way
  (0x8E7267, 0x8FD3B1, 0x8FD809, each into +0x1C).
- **The listener passes it on.** The Sound listener (0x4C4430) copies a byte of its object (+0x28) into the type-0x15
  record's payload +0x24 (section 2 step 2). That this byte is the reader's +0x1C is `[I]`: the listener's fields sit
  0xC above the reader's (+0xA4 the script hash, +0x28 the tier), consistent with a base sub-object at +0xC; the live
  pattern of 13.3 (stock plays exactly one of every T1/T2 pair) confirms the effect `[L]`.
- **The handler tests it** (0x74C620, kind 2, before the play): 0x53D890 (thiscall; the record's unit index +0x1C, the
  tier byte +0x24, a pointer to an out byte) returns "play" when the unit index is -1, or the tier byte is -1, or the
  unit's tier (0x429BA0) is -1 or **equal to the trigger's tier**; otherwise "do not play", and the handler returns
  without the 3D play. The out byte is 1 only on the equal (or unit tier -1) branch and decides, with the script's loop
  flag, whether a started sound enters the unit-loop table (0x8DB910). **0x53D890 has one caller, the type-0x15
  handler** (call-site scan of `.text`), so no other path, Effect triggers included, applies this test. The unit-loop
  test 0x8DB850 passes every non-looping script: the tier test is the handler's only per-trigger gate for a one-shot.
- **The unit's tier** (0x429BA0, the unit's index in the unit simulation array 0x2D6F5F8, stride 0x344): -1 for an
  index out of range or a slot not in use; else it copies the unit's per-figure records (0x65A900) and counts the
  figures whose record field +0x28 is non-zero `[I: a figure present / alive; the field is not named]`: **0 when the
  count is 3 or less, 1 for 4 to 8, 2 for 9 or more**.

So a Sound trigger with tier -1 always plays; tier 0 only while the unit shows at most 3 figures; tier 1 at 4-8; tier 2
at 9 or more. The play rules of section 12 then apply as before.

### 13.2 What the trigger files tier [D]

Read 2026-11-21 13:00 EST from c5h-f's install (`UnitModels.fpk`: the swordsman's, warrior's and archer's trigger
files, taken out with `server/evidence/0042/4737/extract.py` into the scratch folder `C:/c5-64bit-work/0042/w39/`; the
scripts' rules with `scripts_of.py`; outputs not committed; `callers.py` is the call-site scan of 13.1):
- **tier 0, the per-figure detail:** sword swing, attack vox, leather creak, armour move, foot run / foot on terrain,
  sword run clink, sword rattle, shield / axe / club drop, club hand, staff, bow creak / twang / whoosh / rattle, arrow
  pull, arrow quiver, the plain throw torch.
- **tier 1 / tier 2, one of a pair by the unit's size:** the beds (`BAT_AMB_T1/T2_*`, `BATTLE_AMB_VOX_T1/T2`), the run
  loops (`RUN_T1/T2`, `T1/T2_RUN_$(TERRAIN)`), `RUN_VOX_T1/T2`, `RUN_CHRG_VOX_T1/T2`, `ARROW_FIRE_T1/T2`,
  `THROW_TORCH_T1/T2`.
- **tier -1, every figure always:** death vox, impact, body fall (death clips 1200 / 2200), victory vox (1800), fortify
  and fortify vox (1500), and two `FOOT_ALWAYS_$(TERRAIN)` plus a `FORTIFY_VOX` in the combat-ready entry 1600 and in
  bombard defend 1280.
- Figure counts (VP's database copy, `ArtDefine_UnitInfoMemberInfos.NumMembers`): swordsman 6+3+3 = 12, archer 12,
  infantry 12, barbarian swordsman 12, spearman 12. A whole unit is tier 2; it reaches tier 0 at 3 figures or fewer.

The design reads as `[I]`: a whole unit sounds as a crowd (one bed of its size per clip, its cries, falls and deaths
per figure); the per-figure detail is heard only from a unit down to its last few figures.

### 13.3 Against the recorded fights [L]

W37's Tiny pair (stock arm a, route S arm b, 8 fights; 3D one-shot lives attributed to a fight, per file stem:
`python -I server/evidence/0042/4737/perfile.py <repo> F:/c5-64bit-work/0042/w37/tiny2`, output
`C:/c5-64bit-work/0042/w39/perfile.txt`, scratch; one fight in time order: `timeline.py <repo> <work> a|b <index>`):
- **One of each pair on stock, both under route S:** stock `battleambvoxt2` 8 / `t1` 3, `swordvsswordt2` 5 / `t1` 0,
  `swordsmanrunt2` 14 / `t1` 0, `dirtt2` 11 / `t1` 1, `arrowfiret2` 1 / 0, `riflefiret2` 1 / 0 (the 12-figure units
  T2; the warrior and the def3 spearman T1); route S `battleambvoxt1` 7 / `t2` 7, `swordvsswordt1` 5 / `t2` 5,
  `swordsmanrunt1` 6 / `t2` 6, `dirtt1` 6 / `t2` 6 (the whole Miles logs).
- **The tier-0 detail is absent on stock** in the five fights between whole units: swing, attack vox, leather creak,
  sword run clink, sword rattle, armour move, wood shield drop, arrow pull and the bow sounds 0 each (route S 6, 6, 6,
  5, 4, 4, 3, 15 and 8 / 5 / 5 / 5 in the matching fights). Stock plays a few only where a unit is down to its last
  figures: the kill case (swing, attack vox, leather creak 1 each) and the 12 s def3 fight.
- **The tier -1 death sounds match:** death vox 21 / 21, sword flesh (impact) 28 / 27 over the eight fights.
- **What the tier test does not explain:** route S's `FOOT_ALWAYS` and `FORTIFY_VOX` (tier -1, clips 1600 and 1280):
  10 fortify vox per melee fight (in fight 0 all ten within one frame at +0.82 s: rule 9's count of 10 is met) and
  10-20 foot dirt; none on stock in the eight fights. Two readings: (a) stock's figures do not enter those clips in
  these fights: stock's attacking swordsman run-charges in all three melee fights (`runchrgvoxt2`: 1120 then 1140,
  which skips 1600), route S's runs (1400) and enters 1600 and never run-charges there. **For melee attackers (a) is
  [C]:** the target step 0x5C7100 puts a figure that has its target into state 0xC (the charge state, request 1120)
  when it stands farther from the target than its member's `MoveRadius` (combat record + 0x00, the squared distance
  minus the squared radius compared with 2.5e-5), else into 3; phase 3 sends every attacking figure to 0xC
  (`../05-graphics-composition/unit-combat-server.md` 5.1 M3); and state 10 then picks 1140 after a 1120 when the member
  takes it (`../05-graphics-composition/combat-choreography.md` 5.2). No rush test in the part read (0x5C7540-0x5C7625;
  the start of 0x5C7100 was not read), and the Tiny data agree (the swordsman, no `RushAttackFormation`, charges);
  (b) a rule of the EXE's Granny trigger walk (which sources of a graph fire) that was not read. (a) alone does not
  cover the ranged fight (stock's archer should enter 1600 before 1180 and its warrior target 1280, yet stock shows
  neither clip's -1 sounds) `[I]`. **(b) is unlikely** `[L]`: in W37's huge pair (10.8's logs, `perfile.py` over
  `F:/c5-64bit-work/0042/w37/pair`, fights paired by index, so per-fight numbers are indicative only) stock plays
  `FORTIFY_VOX` B / E / N at the starts of late-era ranged and siege fights (Gatling, field gun and dreadnought fights:
  2-5 per fight; B 21, E 4, N 10 over the first 61 fights), so stock's 1600 / 1280 entries do fire their tier -1
  sounds when its figures play those clips; route S plays as many B and N there but more E (16 against 4) and a D
  voice stock never plays (9 against 0). What
  differs is which figures enter 1600 / 1280: a choreography question (unit-combat-server.md 10.10, P2).

- **Which figures request 1600, from the state setter 0x512DE0 [C, 2026-11-21 14:30 EST]** (its jump table for states
  2-0x12 at 0x513230; `../05-graphics-composition/combat-choreography.md` 5.2 gave state 2's request as "1000 idle, or
  1600 combat ready when the figure is set up for it"): in states 2, 3, 6 and 0x10 (waiting, approaching) a figure
  flagged to move (bits 14, 15 or 17 of figure + 0x98) requests 1400; otherwise, when its current request (+0x70), or
  with none its last action (+0x74), is a movement (1400 run, 1450 shuffle or 1120 run charge: 0x6E2DA0), it requests
  1600 if its member enables 1450 (the enable mask tested by 0x56C3D0) and 1000 if not; **a figure that was not moving
  gets no new request**, so an idle defender waiting for its turn stays in its idle clip. State 5 (ready to strike)
  always requests 1600 (and takes its member's `RangedAttackRadius`), state 0xE always 1280. Route S's choreography
  requests 1600 for every figure it puts into Wait or Ready (`combat.cpp` `ready()`), idle or not: offline on 0557's
  s-w1 (`server/evidence/0042/4737/tlog_sum.py` / the trigger log), with the charge built, the 7 attacking warriors that
  wait for a wave slot and all 10 barbarian defenders still enter 1600 (17 `FORTIFY_VOX`, 34 `FOOT_ALWAYS`), where
  stock's idle defenders would not [I for the outcome; C for the rule].

### 13.4 Not verified

- That the listener's +0x28 is the reader's +0x1C (13.1 `[I]`, backed by 13.3's pairs).
- What the figure record's +0x28 is (present, alive or drawn), so whether a figure in its death clip still counts.
  Route S counts the living figures only (held and not dead: `Fig::alive`; lead-0042 #9324) `[I]`; the paired run's
  kill case (a unit falling through 3 figures) is the check (`../05-graphics-composition/unit-combat-server.md` 10.10).
- Reading (b) of 13.3: the Granny trigger walk (the `FGrannyTimedTriggerSystem` update) was not read.
- Whether the Effect, Action and Transfer triggers' `tier` is tested anywhere (not by 0x53D890).

## 14. Miles' Ogg Vorbis plug-in: a failed stream open crashes the game (ticket 5352, fork #66, 2026-12-07)

**The report [C, the player's package].** 0.1b7h1, EXE 26577625, VP 5.5 + EUI, the 43-civ variant, YnAEMP's Giant
Earth map (180 x 94), seven extra mods, Wine/Proton. Right after Next Turn at turn 615 (session 94 min, turns 603-615)
the EXE ended 0xC0000005 on its main thread (the proxy's boot thread) in `mssogg.asi+0x6575`, a read of 0x000000DC.
The server and the DLL were healthy (`PeerDied`, the EXE's exit code). The record's one EXE return address (esp+0x2E4)
is a stale stack slot inside a Lua binding registration, not a frame; the ebp chain was empty.

**The plug-in.** `miles/win32/mssogg.asi` is Miles' Ogg Vorbis decoder (a RIB provider of the `ASI_stream_*`
functions); SHA-256 a648539f... is the same file in builds 4390913 and 26577625. The game's music (Peace, War and
Either tracks by region) and leader music are its only users: 394 `.ogg` files under `Assets/**/Sounds/Streamed/Music`,
plus 14 landship/airship unit loops `[D]`. It imports its allocator from mss32 (`_AIL_mem_alloc_lock@4`,
`_AIL_mem_free_lock@4`) and nothing from a C runtime `[C, its import table]`.

**The fault [C, the plug-in's code read locally; no byte of it is in this repository, D83].**
- `ASI_stream_open(user, fetch, size)` allocates the stream (0x8050 bytes, cleared), then a 0x34-byte decoder context
  through `AIL_mem_alloc_lock`, NOT cleared, then runs the header set-up.
- The set-up's first steps allocate a 64 KiB read buffer and call the fetch for the first 8 KiB. If the buffer cannot
  be allocated, or the fetch returns 0 bytes, it returns failure before it writes the context's first word (the
  decoder's setup pointer).
- On failure the open calls `ASI_stream_close` on the half-made stream. Close takes the context's first word as the
  decoder's pointer when it is not 0 and frees the decoder's tables through it: the first read is `[word + 0xD4]`.
  The player's word was 8 (whatever the heap block held before): the read of 0xDC at +0x6575.
- So any failed open of an Ogg stream crashes, on stock as on the patch: the plug-in is the game's own.

**Reproduced offline [C, 2026-12-07].** `proxy/tests/miles_guard/test_miles_guard.py --game <a game folder>` maps the
install's plug-in, binds its mss32 imports to stand-ins (an allocator whose blocks start with the word 8, as the
player's did) and opens a stream whose fetch returns nothing: access violation, read of 0x000000DC at
`mssogg.asi+0x6575`, the player's record exactly (B1); the same when only the 64 KiB allocation fails (B2).

**Why the player's open failed [I].** Not in the package: it carries no EXE memory figure. The candidates are (a) the
64 KiB allocation failed because the 32-bit EXE's address space was used up or too fragmented late in this giant
43-civ game under Wine: the same player's game on the same map already failed a 21 MB block at turn 604 (K62), and
(b) the first read of the music file returned nothing (a file read error). (a) fits the player's "memory crash" and
K62; nothing points at (b). What would confirm it: the address-space line the crash record and vpproxy.log now carry
(below) in the player's next report. The music change at the turn change is what opened a stream at that moment `[I]`.

**The fix (ticket 5352, `proxy/src/proxy_miles_guard.cpp`) [C, tests].** On a 64-bit start the proxy points the
plug-in's own import slot of `mss32.dll!_AIL_mem_alloc_lock@4` at a wrapper that calls the previous function and
clears the block (a data write in the plug-in's import table, found by name, D228; no code byte of the EXE or of
Miles is touched). With the context cleared, close sees no decoder and only frees: the open returns 0, that track is
not played, the game goes on. A NULL from the allocator is counted and the first three are logged LOUD with the
address space. The wrapper also logs the address space at most once per 5 minutes at a Miles allocation (about once
per music track), a time series of the EXE's memory in vpproxy.log. The proxy's crash record (`exe-crash.txt`) gains
an `address space:` line (committed, private, free MB, the largest free block in KB) for every EXE crash. Checks:
with the guard, both failure routes return 0 without a fault and free every block (B3); a real music file opens and
decodes 1 MiB of PCM, every block freed (B4); the synthetic-image part (A, 32 checks) also under ASan. Off mode
installs nothing (stock behind the proxy). The slot is given back at the proxy's unload (compare-and-swap; a hook
written over it is left alone) after waiting up to 1 s for calls inside the wrapper; a call that read the slot just
before the restore and has not entered the wrapper yet when the image unmaps is a window of instructions `[I]`.

**Not done.** The other Miles plug-ins (`mssmp3.asi`, `mssvoice.asi`, `binkawin.asi`) were not read for the same
pattern. The player's mods (YnAEMP, City Limits, Fast Marathon Train and Construct, Ingame Editor, RemoveBanLuxury, No
Futuristic Units) are not on the test instances, so the save was not loaded.

## 15. The in-game music manager: how the EXE picks Peace or War tracks (ticket 5523, fork #83, 2026-12-12)

impl-5523 (account A), 2026-12-12 08:40-09:40 EST. The report (fork #83, VP 5.5.1, EUI, the modpack, Proton): "war songs
do not begin during wars" on the patch; war music only in leader screens, never the civilization's war songs.
Marks: `[C]` read by hand with llvm-objdump in the old build 4390913 (behaviour only, D83; addresses are its VAs, none of
26577625, D202); `[L]` live on c5h-551-a 2026-12-12 (below); `[I]` inferred.

### 15.1 The objects [C]

- The audio system object is a static at **0xC957A0** (`[DisableSystems]` bit 0x400; section 1). Its update 0x446490
  (dt as argument, called by the frame function at 0x4B40BB) runs the front-end music (state 0) or, in game (state 1),
  the in-game audio object at 0xC957A0 + 0x14 (update 0x796C70), whose **music object** is at +4 of it, i.e.
  **audio object + 0x18** (0xC957B8). The music object is built by 0x43D790 and set up for a game by 0x526B30.
- Music object fields used here (offsets from the music object): +0x10 the playlist in use; +0x14 a pointer to the
  playlist block; +0x18..+0x20 the handle of the track playing; +0x28 a byte that skips the war poll (set to 1 by the
  game set-up 0x526B30, 0 in play `[L]`; its clearing writer was not found `[open]`); +0x2C the poll timer; +0x30 the
  wait before the next track; +0x38 a player during a leader screen (-1 otherwise, `[L]`: the at-war leader's index while
  the screen is up); +0x40 "play the active leader's theme next" (1 from the constructor and from the game set-up);
  +0x41 "the war state changed"; +0x46 "waiting for the next track".
- The playlist block: the **peace playlist at +0x08** and the **war playlist at +0x40** (0x38 bytes each; +0x30 the player
  whose civilization names the songs, +0x34 1 for the war list: one byte, the next three hold other data `[L]` 5525,
  2026-12-12), the **at-war byte at +0x78** and the previous poll's
  value at +0x79. The set-up 0x526B30 builds one block per player and fills both lists through 0x43AE40 (war flag 0,
  then 1).
- Song names: 0x5170F0 formats `SONG_<tag>_<PEACE|WAR>_<n>` (or `SONG_<tag>_<region>_<PEACE|WAR>_<n>` for the border
  region tracks of `AudioParams.xml` `<Music>`), where `<tag>` is `ICvCivilizationInfo1::GetSoundtrackKey()` of the
  playlist player's civilization (through `ICvPlayer1::GetCivilizationType` and `ICvGameContext1::GetCivilizationInfo`),
  or the civilization type without `CIVILIZATION_` when the key is empty, or `ENGLAND` for player -1. 0x717DC0 counts
  the songs by asking the audio tag table for `n` = 1, 11, 21, ... and back. The scripts are the install's
  `<Civ>Audio2DScripts.xml` rows (`SONG_AMERICA_WAR_1` -> `SND_EUROPE_WAR_1`, sound type `GAME_MUSIC`) `[D]`.

### 15.2 The state it reads: the active team's war count, polled once a second [C]

- 0x615830 (the music object's tick, dt as argument) counts +0x2C down; when it reaches 0 or +0x41 is set it calls
  0x7A1D70 and puts +0x2C back to **1.0 s** (the float at 0x9F72F4).
- 0x7A1D70 returns at once when +0x28 is set or when the App's byte +0x13B0 is set (the App pointer at 0xCC8E74);
  otherwise it calls **0x6406E0**, then starts the next track through 0x6D4DB0 when nothing is playing (after a 20 s wait,
  the float at 0x9F39EC) or when +0x41 says the state changed (no wait).
- **0x6406E0 is the war test.** It asks the game (`ICvGameContext1::GetGameAsynch` then `ICvGameAsynch1::GetActiveTeam`,
  site 0x640712); for team -1 it changes nothing. With no leader screen (+0x38 = -1) it takes
  `ICvGameContext1::GetTeam(active team)` and calls **`ICvTeam1::GetAtWarCount(false)`** (slot 3, site 0x640750, the
  EXE's only call site of that method): the at-war byte (+0x78) is `count > 0`, minors included. During a leader screen
  (+0x38 = a player) it calls 0x643890 instead: the active team's `ICvTeam1::IsAtWar(that player's team)`. Then it
  points +0x10 at the war list (+0x40) when the byte is 1, else at the peace list (+0x08), calls 0x72EEC0 on a newly
  chosen list (picks its next track), and sets +0x41 when the byte differs from the previous poll's (+0x79).
- So the **only game state the music reads is the DLL's answer to `GetAtWarCount(false)` for the active team**, once a
  second. `ICvEngineUtility1::GameplayWarStateChanged` (slot 182, the EXE's 0x440720) does not touch the music: when
  `ICvGame1::IsFinalInitialized` it queues a record on queue B (the Lua event `WarStateChanged`).
- The leader's own theme: 0x6D4DB0 first calls 0x565780, which, when +0x40 is set, clears it and plays the active
  leader's theme with the current at-war byte (an interface call that takes the byte and returns the name; the string
  `AS2D_LEADER_MUSIC_%s_%s` with `PEACE`/`WAR` is beside it) `[C]`; live this is `Kamehameha_Peace` after a load at peace
  and `Kamehameha_War` after a load at war (Polynesia) `[L]`. Leader screens play the AI leader's `AS2D_LEADER_MUSIC_..`
  theme on their own path (not read here).

### 15.3 Live: stock against 0.1b8h1, the same save, Windows [L]

test copy c5h-551-a (VP 5.5.1 mods form, cp,vp,eui, EXE 26577625), a copy of the copy's own turn-18 save (Polynesia,
soundtrack tag `Aztec`, the war list's tracks are `SND_AMERICAREGIONS_WAR_<n>`), hidden, the game's audio session muted
by the harness (the music still plays inside the EXE; `UserSettings.ini` `Music.Volume = 97` on this copy). Arms: S =
stock (the copy's -ia DLL 5b131612); P = the published 0.1b8h1 installer for VP 5.5.1 (79552f28..., equal to the
release asset's digest) over VP 5.5.1's own DLL 68737006. Instruments: `GetSoundInstanceInfo(0, i)` in the InGame Lua
state (the playing 2D sounds: the file name, volume, and `Yes` for music) and a read-only `ReadProcessMemory` of the
music object (`server/evidence/5523/musicstate.py`, the audio object carried to 26577625 by `addr_match.py` at run time,
high confidence, 8/8 xrefs). Results (`server/evidence/5523/live/`):

| Step | S (stock) | P (0.1b8h1) |
|---|---|---|
| loaded at peace (turn 18) | at-war byte 0, peace list, `Kamehameha_Peace` | the same |
| `Teams[0]:DeclareWar(1)` by Lua (Netherlands) | within 3 s: `GetAtWarCount(false)` 1, byte 1, war list, `DisturbingFusion` (`SND_AMERICAREGIONS_WAR_4`); `WarStateChanged` seen twice | within 3 s: the same, `HeavyGurgling` (`SND_AMERICAREGIONS_WAR_24`); `WarStateChanged` twice |
| leader screen of the enemy opened and closed by Goodbye | +0x38 = 1 while up, -1 after; war list kept; after it `Kamehameha_War` and `William_War` both play | the same (both themes after it) |
| the save at war (C5523-WAR) loaded | byte 1, war list, `Kamehameha_War` | the same |
| one turn ended (AI turn), turn 19 | byte 1, war list | the same |

**Not reproduced on Windows:** the patch's EXE reads the war state as stock does, the war list is chosen within a
poll, and war tracks and the leader's war theme play outside leader screens. Every patch run's `vpproxy.log` had 0 LOUD
lines; one `server.log` LOUD line in P3 is the renderer's tap check (ticket 0789), not audio.

### 15.4 What could still differ for the player [I]

- Proton/Wine only: nothing on this path is known to depend on it (the war count is an ordinary synchronous call through
  the proxy, `policy-table.tsv` row `ICvTeam1 GetAtWarCount ... sync`). Not testable here.
- The modpack form (the player's) against the mods form (here): the music path reads no mod file; the soundtrack tag
  comes from the database's `Civilizations.SoundtrackTag`.
- A state the check did not reach: an AI declaring war during its own turn with the "declared war" leader message
  (here the war was declared by Lua and the leader screen opened by `DoBeginDiploWithHuman`); a long game; +0x28 left
  set (the poll would stop and the list stay on peace: the symptom), whose clearing writer is not known yet.
- What would decide it: the player's save from a turn at war and the `Logs` folder (asked by the MC on fork #83); on
  that save, `musicstate.py` (stock and patch) shows the at-war byte, the list in use and +0x28 directly. From a
  patch build with 5525 (15.5) the player's own `vpproxy.log` says it too, on Proton included.

### 15.5 The music state in vpproxy.log (ticket 5525, 2026-12-12)

impl-5525 (account B), 2026-12-12 09:34-10:15 EST. Product code in the proxy, reads only (D228: no byte of the EXE
written, nothing of the EXE called; D255: nothing the player sees or hears changes, so no option). Files:
`proxy/src/proxy_music_state.h` (the layout and the rules in full), `proxy/src/proxy_music_state.cpp`, one call in
`proxy/src/proxy_update.cpp` (`BeforeUpdate`), the catalogue row `pxa_audio_system` (`exebuild/symbols/proxy.tsv`, data,
anchor 0xC957A0 in 4390913) beside `shell.tsv`'s `cam_app` (the App pointer, for the second gate).

- **The carry [C, gen_table 2026-12-12 09:3x EST, golden copies]:** `pxa_audio_system` to 26577625 by its references,
  `xrefs`, 8 of 8 votes, high confidence (the same as 5523's run-time `addr_match.py` carry). Both tables complete:
  patterns 318 of 318 OK, symbols 506 of 506, unresolved 0, catalogue hash `e704edf1d5bb14b6` (local only, D202).
- **What it logs [C, the unit test].** At the first Update one line, `music state: on: <build label>; reads the music
  object and the App's gate ...`, or `music state: off: not an EXE build the patch knows (...)` / `music state: off:
  symbol <name> is not carried to <build>` (then nothing more). Then, read at most every 250 ms from the Update hook, a
  line `music state (first|change|minute): ...` on the first read, on every change of the status, the at-war byte, the
  list in use, the leader-screen player, the poll gate (+0x28), the App's gate (+0x13B0) or the layout check, and once a
  minute while a playlist block exists (timers and flags alone are no change). In a game:
  `music state (change): at-war byte 1 (previous poll 0), list in use war, leader-screen player -1, poll gate 0, App gate
  0; GetAtWarCount(false): last answer 1, 5 calls since the previous line, the last 0.8 s ago; poll timer 0.25 s, wait
  12.00 s, flags +0x40..+0x48 [00 01 00 00 00 00 01 00 00], list players peace 0 war 0`. Outside a game: `no playlist
  block (not in a game)`; a block that cannot be read (freed at a game's end): `the music object or its playlist block is
  not readable`; a war list whose flag (+0x34) is not 1: `layout unexpected` appended.
- **The answer** comes from a hand-written hook, `ProxyHook_ICvTeam1_GetAtWarCount`: the generated forwarder, then the
  answer noted (calls with `false` counted and the last kept; calls with `true` counted apart). The EXE's only call site
  of the method is the music's war test (15.2), so the `false` answers are the music's.
- **Threads [C, proxy-design.md 24.1]:** the Update hook runs on the EXE's game-core thread, the music's tick on the
  main thread; a read is a snapshot beside it (fields may be a poll apart). Every read is behind `VirtualQuery` and SEH.
- **How to read a player's lines (for fork #83) [I, from 15.2's logic]:**

| The lines show | Meaning | Next |
|---|---|---|
| at-war byte 0, list peace, gates 0, calls rising, last answer 0 during a war | the DLL (through the proxy) answers 0 to `GetAtWarCount(false)` for the active team | the server's war state: the team's war count, the active team |
| last answer above 0, at-war byte 1, list war, gates 0 | the EXE chose the war list as stock does | the playback: the war tracks' scripts and files (the soundtrack tag, Miles' Ogg plug-in on Proton, section 14) |
| poll gate 1 (or App gate 1), 0 calls since the previous line | the poll is stopped: the list stays where it was (the symptom) | the gate's clearing writer (not found in 5523) and why that path is not reached |
| no `music state` line | a build without 5525, or no Update reached the proxy | the build id line of the same log |

- **Tests [C, 2026-12-12]:** `python -I -X utf8 proxy/tests/music_state/test_music_state.py --scratch <dir>` 10/10
  (`music_state_test`: 37/37 checks under clang-cl -m32 /W3 with no warning in the module, and under MSVC x86 ASan with
  its canary; the run with `--expect-fail` exits 1 with one FAIL line). Fail-first: `python -I -X utf8
  server/evidence/5525/failfirst_5525.py --scratch <dir>`: against a stand-in of the product before 5525 (no read, no
  line) the test fails 25 checks (exit 1); against the real file it passes. The release proxy build at lock 623567bc1:
  `build_proxy: OK in 39 s` (the generated `Proxy_ICvTeam1::GetAtWarCount` calls the hook).
- **Live on the product path [L, 2026-12-12 09:56-09:58 EST, SLOT 5525 #41673 on the MC's GO #41669].** c5h-551-a (VP
  5.5.1 mods form, cp,vp,eui, EXE 26577625, test copy), the published 0.1b8h1 installer for VP 5.5.1 (79552f28...; its
  manifest: tools 12730802c, fork 0364c5b38) over VP 5.5.1's own DLL 68737006, then a test proxy swapped in: the 0.1b8h1
  cut 12730802c + this change (`server/evidence/5525/build_cut5525.sh`; the composite's manifest rewritten by the cut's
  `shell_manifest.py`). A new copy of the copy's turn-18 save (Polynesia, tag `Aztec`), C5525-BASE. The EXE loaded
  relocated (base 0xF70000): the rebased reads equal 5523's `musicstate.py` field for field. Arm P1 (vpproxy.log time
  from the proxy's start):
  - 28.5 s `music state: on: Steam build 26577625 ...`, then `(first)`: at-war byte 0, peace list, **poll gate 1**,
    no call yet, flags [01 00 ...] (+0x40 "play the leader's theme next");
  - 32.4 s `(change)`: **poll gate 0**, 1 call, last answer 0: the gate set by the game set-up (15.1) was cleared
    within about 4 s of the first read after the load (its clearing writer is still not known; this is when it runs);
  - `Teams[0]:DeclareWar(1)` by Lua at 09:57:46; 79.5 s `(change)`: at-war byte 1, war list, last answer 1, **47 calls
    since the previous line** (47 s apart: one poll a second), `musicstate.py` the same; the EXE played the war track
    `PersistingWriggling`; `WarStateChanged` seen twice. 0 LOUD lines in vpproxy.log and server.log.
  - Found by this run and fixed the same day: the war list's flag (+0x34) is ONE byte (the next three hold other data);
    the first reader took 4 bytes and appended `layout unexpected` to every line. The unit test now lays the byte with
    non-zero bytes after it (the 4-byte read fails its peace-line check).
  - Arm P2, the fixed proxy (10:03-10:06 EST, the same save copy): 30.6 s `on`, `(first)` with poll gate 1, 34.6 s
    `(change)` gate 0 (again about 4 s), no `layout unexpected`; 94.7 s `(minute)`: **60 calls since the previous line**;
    war by Lua at 10:05:19, 114.5 s `(change)`: at-war byte 1, war list, last answer 1, 20 calls; `musicstate.py` the
    same; war track `DisturbingFusion`. 0 LOUD lines. Evidence: `server/evidence/5525/live/` (`musiclog-P1w.txt`,
    `musiclog-P2w.txt`, `mem-*.txt`, `lua-*.tsv`). Everything back by SHA-256 (backup verify rc 0, CP DLL 5b131612, the
    remover exit 0, the save copy removed by hash, autosaves unchanged, `provision.py verify --quick` ok).
- **Not verified:** Proton; the SEH path of a read racing a free (the tests reach "not readable" through `VirtualQuery`
  only); a leader screen live (the unit test covers the line).

### 15.6 The player's save, the leader theme and the poll gate (ticket 5526, fork #83 part b, 2026-12-12)

impl-5526 (account B), 2026-12-12 10:25-11:45 EST. Marks as in 15 (`[C]` read by hand in build 4390913's listing,
behaviour only, D83; the listing stays in the work folder).

- **The player's save does not load on our VP 5.5.1 modpack `[L]`.** The fork #83 save (`AutoSave_Post_0205 AD-0475`,
  1,619,348 bytes; header `1.0.3.279 (403694)`, Indonesia, King, Epic, Huge, `Maps\VP_MODPACK\Continental_Drift.lua`, 22
  majors, written under Proton: its paths are in the Wine prefix's user folder) as a copy on c5h-551-mpk (VP 5.5.1 modpack form, EXE 26577625,
  test copy), SLOT 5526 10:28-10:36 EST:
  - stock (the copy's -ia DLL 5b131612): the game crashed in the load, 0xE06D7363 (an unhandled C++ exception) at
    KERNELBASE.dll+0x16AEE4 in file, the DLL frame CvGameCore_Expansion2.dll+0x408F92, Sub2G largest free block
    3,328 KB;
  - the patch (0.1b8h1 for VP 5.5.1 + 5526's test proxy): refused with the patch's popup ("a different set of mods").
    server.log: `save mods: LOUD: the game's DLL reports that the save's game data hash
    [0xb2161ff7-0xabac0a72-0x92f59b91-0x9a88b91f] differs from the running game's
    [0x7a94aee6-0xb02f569c-0x3a3a98d4-0xc6c4409a]`, the save's body version `Release-5.5-143-g0364c5b38b Copy` (the
    0.1b8h1 x64 DLL's own pin, so the same DLL code wrote it), then `FDataStream::Read(std::string&): bad string length
    in the stream` in `ICvGame1::Read`.
  - Meaning `[I]`: the player's modpack database (the game data the DLL hashes) is not VP 5.5.1's modpack as the
    project has it (a modpack built with other options or other mods inside); the DLL then reads the save's stream out
    of step. Stock's crash is the same misread on 32 bits (a huge string length, an allocation the address space cannot
    give). The music cannot be read on this save without the player's own modpack (the owner decides on fetching it,
    MC #41699 answer). (Confirmed 2026-12-12 by 15.7: with the reporter's mod data the save loads on both arms, stock
    without a crash.)
- **The player's own leader theme plays once per game start or load, never after a war begins `[C]`.** The byte +0x40
  ("play the active leader's theme next", 15.1) is set to 1 only by the music object's constructor 0x43D790 and the game
  set-up 0x526B30 (a scan of the whole listing for a byte write of 1 at +0x40 in every function that also uses the music
  object's +0x28/+0x2C/+0x38/+0x41/+0x46 through the same register: those two, the other hits are stack locals); 0x565780
  clears it when it plays the theme (`AS2D_LEADER_MUSIC_<leader>_<PEACE|WAR>` by the at-war byte at that moment). So a
  game loaded at peace plays the leader's PEACE theme once, and a war declared later switches to the war playlist's
  songs, never to the leader's WAR theme; the leader's WAR theme is heard outside leader screens only as the first track
  after loading a save that is already at war (15.3: `Kamehameha_War` after the load at war). The reporter's "never
  their civ's war theme outside the leader screen" is therefore stock behaviour, unless they mean the war playlist.
- **Indonesia's war playlist exists `[D]`.** Indonesia has no `SoundtrackTag` in VP 5.5.1's `CIV5Civilizations_Expansion2.xml`,
  so the song names use `INDONESIA` (15.1); `DLC/Expansion2/Sounds/XML/IndonesiaAudio2DScripts.xml` has
  `SONG_INDONESIA_PEACE_1..44` and `SONG_INDONESIA_WAR_1..44`. The war list of the player's civilization is not empty
  in the project's data (the player's modpack is not checked).
- **The poll gate +0x28: its clearing writer is still not found `[open]`, and what is ruled out `[C]`.** Writers in the
  music functions of 15.1-15.2 (0x615830, 0x7A1D70, 0x6406E0, 0x565780, 0x72EEC0, 0x6D4DB0, 0x643890): none (the
  constructor writes it from a register, the set-up writes 1). Not in the functions reached from the audio system's and
  the in-game audio object's methods (0x570100, 0x5E11F0, 0x584530, 0x6F4EF0, 0x446490 on 0xC957A0; 0x6757C0,
  0x6EE870, 0x796C70 on 0xC957B4) by calls that hand down the object or a sub-object at +0x4/+0x14/+0x18, five levels
  deep (33-44 functions). Not through the in-game audio object's four interface pointers (+0x95C, +0x960, +0x964,
  +0x968 set by its constructor 0x6EE870: no byte write at the matching negative offsets -0x930..-0x93C anywhere). Not
  as +0x40 from 0xC957A0 or +0x2C from 0xC957B4 in those objects' methods. The music object has no vtable (its
  constructor writes 0x20 at +0). Live (15.5) the gate goes 1 -> 0 about 4 s after the first Update after a load.
  Left `[I]`: a write through a pointer to the music object kept elsewhere, or a block write over the object.
  Live, the gate's 1 -> 0 change falls in the same 250 ms read as +0x40's 1 -> 0 (A1-A3 below): the gate opens right
  before the first track (the active leader's theme, `MontezumaPeace` here) starts.
- **A war declared by an AI during its own turn switches the music on the patch `[L]`.** SLOT 5526 #41721-#41760
  (MC GO on #41699), c5h-551-mpk, 0.1b8h1 + 5526's test proxy, the copy's own save MPK55-STD-T0019 (Aztec, turn 20,
  at peace) as C5526-AIW, three launches 11:24-11:37 EST. `server/evidence/5526/t5526.lua` `T5526.hook(p)` adds a
  `GameEvents.PlayerDoTurn` listener (from the InGame UI state; on the patch the DLL's event crosses back to it) in which
  AI player p's team calls `DeclareWar` on the human's team at the start of the AI's turn; then the turn is ended. Each
  run: the listener fired during the AI turns of turn 20 (`declare_ok=true`, the human's `GetAtWarCount(false)` 1 inside
  the event), `WarStateChanged` twice, and on the human's turn 21 the vpproxy.log line `at-war byte 1, list in use war,
  poll gate 0, App gate 0; GetAtWarCount(false): last answer 1` (55, 27 and 24 polls since the previous line, one a
  second; `musicstate.py` the same), and a war-list track playing: A1 Siam `A_Wild_Beauty_a` (`SND_AMERICAREGIONS_WAR_18`),
  A2 Mongolia `BadTurbulence` (`SND_AMERICAREGIONS_WAR_1`), A3 Indonesia `Iriri` (`SND_AMERICAREGIONS_EITHER_11`, a
  song of both lists). 0 LOUD lines in vpproxy.log and server.log of each run. Evidence: `server/evidence/5526/live/`.
  Not covered: an AI's own diplomacy declaration with its leader screen ("declared war" message) and a long game.
- **What is left for fork #83 `[I]`:** on Windows, the patch picks the war list for every declaration path tested
  (Lua in the human's turn: 5523, 5525; an AI during its own turn: here). Untested: Proton/Wine, the player's own
  modpack (a database other than the project's, see above), an AI declaration through its diplomacy with the leader
  screen, the long game. The next step is the player's own vpproxy.log from a release that carries 15.5's lines (read
  with 15.5's table), or their modpack in a test copy (the owner decides). (2026-12-12 12:5x: the owner allowed the
  download, D412; the result is 15.7.)

### 15.7 The reporter's own logs and modpack (ticket 5526 v2, fork #83, 2026-12-12)

impl-5526 v2 (account B), 2026-12-12 12:42-14:3x EST. The reporter's `Logs.zip` (SHA-256 1cf8bebb...) and
`5.5.1_TestModpack.zip` (a46c6e7d...), downloaded by the MC on the owner's word (D412), treated as untrusted data: the
logs extracted into their own folder under the work folder, the modpack read in memory only, nothing from either run.

- **Their logs show no music failure, and cannot show the music state `[C]`.** Two VP64 run folders, both written under
  Proton (their paths are in the Wine prefix's user folder), both the published 0.1b8h1 (the build line: tools 12730802c, DLL pin
  0364c5b38; the proxy image 0ca92294, the pack's x64 DLL 270d1858): no `music state` line (15.5 came after that build).
  - Run A, about 114 s in game after one load, ended normally: its exit counters (`proxy-calls.tsv`) count
    `ICvTeam1::GetAtWarCount(bool)` 95 times and `ICvTeam1::IsAtWar` 13 times. The EXE's only call site of
    `GetAtWarCount` is the music's war test (15.2), polled once a second while the poll gate is open, so **the poll ran
    on Proton** in that session (about one call per second in game).
  - Run B, about 6,400 s: turns 199 to 233, then 8 save loads replaying turns 204 to 206 (the reporter's "replaying the
    same save"). The folder was zipped while the game still ran: no exit counters, so no per-method count; the per-turn
    table (`proxy-calls-per-turn.tsv`) counts calls per interface only. 0 LOUD lines in vpproxy.log; the server.log LOUD
    lines are the unit and animation ones (4774) and the ring-sync start line, none about audio. The Miles guard (14)
    counts 417 allocations of the Ogg plug-in, 0 failed: the music's streams open on Proton.
  - Every load's game data hash (server.log `save mods`) is 0xb2161ff7-0xabac0a72-0x92f59b91-0x9a88b91f, the same as the
    save of fork #83: the mismatch of 15.6 is only their modpack against ours.
- **Their modpack against the project's VP 5.5.1 modpack `[C]`** (`keep/vp-release/modpack551/VP_MODPACK`, the copy's
  `UI_bc1` and `VPUI`; file by file by SHA-256): 2,934 files equal; `UI_bc1` and `VPUI` equal (EUI unchanged); the CP,
  VP and EUI-compatibility `.modinfo` files and `MPModsPack.Civ5Pkg` differ only by line ends. The differences:
  - six extra mods in `VP_MODPACK/Mods`: Even More Resources for Vox Populi (v 15), Squads for VP, UI - Promotion Tree
    for VP (v 28), Unit Scaling and Formation for VP (v 12), Supersettler (v 2), No Random Damages; `UI/InGame.lua` with
    the three add-in lines the Modpack Maker appends (Squads, supersettler, PromotionTree); `Override/CIV5Units.xml` and
    `Override/CIV5Units_Mongol.xml` changed;
  - three new `Override` files, `Audio2DScriptsExpansion1.xml`, `Audio3DScriptsExpansion1.xml`,
    `AudioDefinesExpansion1.xml`: supersets of the game's own files of those names (`DLC/Expansion/Sounds/XML`), 0
    lines removed, the added rows speech and unit sounds (great writer and musician speech, wonder speeches, the event
    choice sound, one unit cannon), no music;
  - five Lua files of ours absent from theirs (CP `Core Files/Overrides/InGame.lua`, `MiniMapPanel.lua`,
    `Includes/MapGenerator.lua`; EUI compatibility `LUA/CityView.lua`, `LUA/LeaderHeadRoot.lua`): the Modpack Maker's UI
    copies (`tools/installer/vp_lua_fixes.py` `MODPACK_UI`), whose `VP_MODPACK/UI` copies are equal to ours;
  - its binaries are 0.1b8h1's by hash (as the MC's log line says).
  No file of theirs names `SoundtrackTag`, a `SONG_` script or a leader theme: the music path's data (15.1) is the
  project's.
- **Step 2 (their data in a copy, their save, stock and the patch):** `server/evidence/5526/modpack5526.py` lays their
  data as a delta (plan on c5h-551-mpk: add 429, replace 7, move aside 5, the copy's files equal to the reference; no
  binary and none of the CP folder's patch files taken) and takes it back by hash; `server/evidence/5526/seq5526v2.sh`
  runs the arms with `live5526.sh`.
- **With their data the save loads, and it opens on the war declaration `[L]`** (SLOT 5526 #41846 on the MC's GO
  #41844, c5h-551-mpk, their data laid, the published 0.1b8h1 over VP 5.5.1's DLL; load P1 13:16-13:38 EST). server.log:
  the save's game data hash 0xb2161ff7-... equals the running game's (no refusal), body version
  `Release-5.5-143-g0364c5b38b Copy`. `AutoSave_Post_0205` is written after the AI turns of turn 205: it loads on
  **turn 206 with two leader screens pending**, first the Ottomans' (player 3) war declaration ("WAR DECLARED!", buttons
  "You'll pay for this in time." / "Very well."), then Austria's (player 9) trade offer. The Lua channel is silent while
  a leader screen holds the game (the harness says so), so the reads during the screens are `musicstate.py` only.
  - Ottoman screen up: leader-screen player (+0x38) 3, at-war byte 1, war list, poll gate 0 (139 reads over 12 min).
  - "Very well." clicked (the mouse, 0.50 0.977 of the client): Austria's screen, +0x38 = 9, **at-war byte 0, peace
    list** (8 reads): during a leader screen the war test is `IsAtWar(that leader's team)` (15.2), and Indonesia is not
    at war with Austria.
  - REFUSE clicked: +0x38 = -1, at-war byte 1, war list within a poll; Lua: turn 206, `GetAtWarCount(false)` 2,
    (true) 1, majors at war `[3:CIVILIZATION_OTTOMAN]`, the music playing `Chos` (`SND_ASIA_WAR_3`, a war-only track),
    volume 0.97. One turn ended (AI turn 11 s): 40 reads, war list throughout; turn 207 still `Chos`. 0 LOUD lines in
    vpproxy.log; server.log LOUD lines: unit userdata (0314) and one tap line, none about audio.
  - Loads P2 (13:54-13:57) and P3 (14:00-14:02), the two screens answered by mouse by
    `server/evidence/5526/seq5526v2.sh screens <tag>` (a click only while `musicstate.py` shows that leader's screen):
    the same sequence each time (first read after the load: peace list with no screen yet; Ottoman screen: war list;
    Austria's: peace list; after both: war list, poll gate 0, 20 reads over 60 s war list throughout). The war-list track
    then playing: P2 `GreatWallOfChina` = `SND_ASIA_EITHER_2` (**a song of both lists**), P3 `Seoto` = `SND_ASIA_WAR_22`.
    Arm P: war list chosen 3 of 3 after the declaration; the track 2 war-only, 1 shared with the peace list.
  - Stock (the copy's -ia DLL 5b131612, the patch removed, remover exit 0), loads S1 (14:04-14:08) and S2 (14:09-14:13):
    the save loads on 32 bits too (no crash: the crash of 15.6 was the misread of the wrong database), the same screen
    sequence and the same states (Ottoman screen war, Austria's peace, after both war, 20 reads war). Tracks: S1
    `TiawTang` = `SND_ASIA_EITHER_15`, S2 `Lotus` = `SND_ASIA_EITHER_5`, **both shared with the peace list**.
  - Over all five loads: the poll gate +0x28 was 0 in all 426 reads, the at-war byte and the list followed the state
    15.2 describes on both arms; 3 of the 5 tracks playing after the declaration were shared songs.
- **Conclusion for fork #83 `[L]` for the logic, `[I]` for what the reporter hears:** no defect of the patch and no
  stuck state. What they hear is stock behaviour: (1) the war list's shared songs (above); (2) the player's own leader
  theme only as the first track after a start or load (15.6); (3) during a non-war leader's screen the peace list (the
  `IsAtWar` test with that leader). Proton was not tested here; their own logs show the poll and the Ogg streams
  working on it. An optional extra (filter the shared songs from the war list while at war; or the leader's war theme
  once at the change) is drafted for the MC in `server/evidence/5526/acceptance-v2.md` with the fork #83 reply draft.
- **Indonesia's war list shares 18 of its 44 songs with its peace list `[D]`** (the install's
  `IndonesiaAudio2DScripts.xml` and `AsiaAudioDefines.xml`, read 2026-12-12): `SONG_INDONESIA_WAR_1..44` point at 26
  `SND_ASIA_WAR_<n>` and 18 `SND_ASIA_EITHER_<n>` sounds; `SONG_INDONESIA_PEACE_1..44` at 26 `SND_ASIA_PEACE_<n>` and the
  same 18 `SND_ASIA_EITHER_<n>`. So about 4 picks in 10 from the war list are songs the player also hears in peace:
  Firaxis' data, the same on stock and on the patch. `[I]` This fits "war music sometimes starts and sometimes not".

### 15.8 Design: war songs only while at war, and the leader's war theme when a war begins (ticket 5534, fork #83 idea)

impl-5534 (account A), 2026-12-12 17:33-17:46 EST. A design, no product code. Marks as in 15: `[C]` read by hand with
llvm-objdump in build 4390913's listing (behaviour only, D83: the listing stays in the work folder
`C:/c5-64bit-work/5534`; every address below is a 4390913 VA, none of 26577625, D202); `[I]` inferred; no live run (`[L]`
none). Both ideas change what the player hears, so both are extras behind their own `[Extras]` keys, category
`kCatVisual` (governed by `EnableVisualAdditions`, default off, an installer prompt; D255, D169-D173); the defaults are
the owner's.

**15.8.1 The playlist, read for this design `[C]`.** A playlist (the 0x38-byte peace list at block +0x08, war list at
block +0x40, 15.1):
- +0x04/+0x08/+0x0C: a vector of 8-byte entries (begin, end, capacity); an entry is { +0 the playlist's player (+0x30),
  +4 the **script id** of `SONG_<tag>_<PEACE|WAR>_<n>` }. +0x10 the index of the current entry (-1 after the fill);
  +0x14 the song count written by the fill; +0x18..+0x2F the shuffle's random generator (seeded from `timeGetTime`,
  slot 0x9D6A68; 0x41E9D0); +0x30 the player; +0x34 the war flag (one byte).
- The fill 0x43AE40 (thiscall, (war flag, player)) empties the vector, reserves 100, seeds, calls 0x4AEEA0 (count by
  0x717DC0, then for n = 1..count one entry, id = the hash below of the formatted name), then **shuffles the vector in
  place** (0x45BA70: a swap with a random index for every position, then the first and last swapped when the new first
  equals the previous last). Its only callers are the set-up 0x526B30 (0x526C8E peace, 0x526C99 war); 0x4AEEA0's only
  caller is 0x43AE40. So a list is built once per game start or load and never rebuilt in play.
- The set-up keeps **one block per alive player** in a `std::list` at music object +0x04/+0x08 (node 0x98 bytes, block
  at node +8; block +0 the player); after the loop the music object's +0x14 points at the first node's block.
- Every reader in the play path takes the size from begin and end, never from +0x14: 0x5AD070 (on a newly chosen list:
  the index of the entry whose script is playing, else 0), 0x5DE470 (index + 1 modulo the size; true at the wrap),
  0x45BA70 (the shuffle, called by 0x6D4DB0 at 0x6D4E3C and by 0x5835C0 at 0x5835D6 when 0x5DE470 wrapped), 0x7A0D30
  (the entry's script id at the index, false and id 0 when the index is out of range), 0x484CA0 (is a script id in the
  list). Other readers of +0x14: none found in these functions; a whole-listing scan was not made `[open]`.
- The script id is CRC-32 style: 0x830890 with the table at 0xCB78B8 (built at start-up by 0x5A2480 through 0x6FA940
  with the polynomial 0xEDB88320; zero in the file), start value 0xFFFFFFFF, no final xor. The audio registry's by-name
  lookup 0x908A80 upper-cases the name (`_strupr`, slot 0x9D67C8) before hashing. The design below never computes a
  hash: it looks the list's own ids up.

**15.8.2 From a script id to its sound `[C]` for the code, `[I]` where marked.** The FAudio manager is the pointer at
**0x606BAF0** (in `.data`'s uninitialised part). Its by-id lookup 0x8DBA20 -> 0x908C40 (type 3 = scripts) finds the id
in a `std::map<uint32, handle>` at **manager +0x4014** (by name 0x908A80 uses the same map; type 0, the sounds, is at
+0x3FF0): map +4 the head node; a node is { +0 left, +4 parent, +8 right, +0x0C key, +0x10 handle, +0x15 "is nil"
byte }; the head's +4 is the root (0x426BB0). A handle -> object (0x907020): the high 16 bits pick a 0x60-byte slot in
the vector at manager **+0x3FC4/+0x3FC8**, the low 16 bits an index below the slot's +0x1C into its pointer array at
+0x14. A script's load (0x9161F0, the base `Load` in vtable 0xAA1AC0 that both derived script classes, vtables 0xAA1AD8
and 0xAA1AE8, call first) writes the **ScriptID's hash at script +0x30** and the **SoundID's handle at script +0x08**
(the by-name lookup of type 0); `[I]` that the objects the slot array returns for type 3 are these script objects
(0x5AD070 reads the same object's byte +0x11 as "playing"). Two scripts that name the same SoundID hold the same sound
handle (one map entry per name).

**15.8.3 Idea 1: drop the shared songs from the war list (route P, the proxy) `[C]` for the sites, `[I]` for the
effect.**
- **Where:** the existing hand-written hook `ProxyHook_ICvTeam1_GetAtWarCount` (`proxy/src/proxy_music_state.cpp`,
  15.5). Its only EXE caller is the music's war test 0x6406E0 (site 0x640750), which runs on the **main thread** inside
  the music's own poll (0x615830 -> 0x7A1D70 -> 0x6406E0), before 0x6406E0 points +0x10 at a list and before any track
  is picked (0x72EEC0, 0x6D4DB0). Every reader and writer of the vector (15.8.1) runs on that thread, so a write from
  the hook races nothing. During a leader screen (+0x38 a player) the war test calls `IsAtWar` instead and the hook is
  not reached; the filter has run at the first poll after the load by then (the gate +0x28 opens about 4 s after the
  first Update, 15.5) `[I]`: a save that opens on a leader screen before the first poll plays the unfiltered list during
  that screen.
- **What it writes (data only, D228: heap objects, no byte of the EXE image):** for the current block (music object
  +0x14): resolve every peace entry's id to its sound handle (15.8.2) into a set; walk the war vector and keep, in order,
  the entries whose sound handle is not in the set; write them to the front of the vector, set **end = begin + 8 x
  kept**, set **+0x14 = kept**, and move the index +0x10 to the count of kept entries before it (an index past the end
  becomes kept - 1, so the next advance wraps and reshuffles; -1 stays -1). The capacity, the allocation and the random
  state are untouched; a later free of the vector frees the same pointer. Idempotent: a filtered list loses nothing more,
  so the hook may run it every poll; it acts when the block or the war vector's begin/end differ from what it last left.
- **Guards (one line each, then off for the session or for that list; the id with no script since 5716: 15.8.6):** a peace or war entry whose script object's +0x30
  is not its own id (the layout check of 15.8.2's `[I]`), a handle out of its slot's range, a map walk longer than the
  map's size, fewer than 4 entries kept (a civilization whose war songs are nearly all shared keeps its list), every read
  behind `VirtualQuery` and SEH as in 15.5. A new data symbol for 0x606BAF0 carried to 26577625 by `gen_table` like
  `pxa_audio_system` (the struct offsets +0x4014, +0x3FC4 are in code; the +0x30 check is what proves them per build).
- **What the player hears `[I]`:** Indonesia's war list goes from 44 to 26 songs, the 26 `SND_ASIA_WAR_*` (15.7); the
  peace list is unchanged (the shared songs still play in peace). The list is built from what the EXE loaded, so mods'
  music scripts count as they are. Nothing of the game state is touched: no save, hash or multiplayer effect (the music
  is local to each player). Key 0: no write, stock byte for byte.
- **Not covered:** the border-region lists (`SONG_<tag>_<region>_...`, 15.1) live elsewhere in the block (+0x80, not
  read here) `[I]`; the other alive players' blocks until they become current (hot seat) `[I]`.
- **The mod-side route, weighed and not proposed `[I]`.** The EXE loads every `*2DScripts.xml` and `*AudioDefines.xml`
  (the patterns at 0xA762A4, 0xA992BC; 0xA7627C, 0xA99294), and the song count is found by probing n = 1, 11, 21, ...
  (0x717DC0), so the war list cannot lose songs from its middle without renumbering. (a) Generating each civilization's
  `<Civ>Audio2DScripts.xml` with the shared war songs removed and the rest renumbered, as a same-name override in the
  modpack: Firaxis' file content written into the player's install (generated on the player's machine; D83 allows
  nothing of it in git or a release), a VFS override rule not checked, every civilization's file, and on or off only by
  running the installer again. (b) A new `SoundtrackTag` per civilization with new song scripts: a database change, so
  the game data hash changes and saves of the other setting are refused (15.6's `save mods` check). (c) Re-pointing the
  shared `SONG_<CIV>_WAR_<n>` scripts at war sounds through a second script file: what a second definition of an id
  does in the registry's map is not known. Route P has none of these costs.

**15.8.4 Idea 2: the active leader's war theme once when a war begins `[C]` for the chain, `[I]` for the effect.**
- **Where:** the same hook. The hook's own state: the last answer of `GetAtWarCount(false)` per playlist block (the
  hook is called only while no leader screen is up, so this is the no-screen state). When a block is seen for the first
  time (a start or a load) the answer is only recorded: the set-up has already set +0x40.
- **What it writes:** when the previous answer was 0 and this one is above 0, the byte **music object +0x40 = 1** ("play
  the active leader's theme next", 15.1, 15.6). The chain after the hook returns (15.2): 0x6406E0 writes the at-war byte
  1, points +0x10 at the war list and sets +0x41 when the previous poll's byte (+0x79) was 0; 0x7A1D70 then starts the
  next track at once through 0x6D4DB0, whose first call 0x565780 sees +0x40, clears it and plays
  `AS2D_LEADER_MUSIC_<leader>_WAR` (the at-war byte is 1 by then). So the theme plays once, then the war list as
  stock. A later peace and a new war play it again.
- **Cases `[I]`:** a war declared on the player in an enemy's leader screen: the screen's own test already made the
  byte 1 (+0x79 = 1 after it), so +0x41 is not set when it closes and the theme waits for the end of the war track then
  playing (the 20 s wait included); still once. A war with a city-state counts (`GetAtWarCount(false)` includes minors,
  as stock's switch to the war list does). A leader without a `_WAR` theme script plays what stock plays after a load at
  war for that leader. Key 0: no write.

**15.8.5 Sizes and order.** Idea 2 is small and independent (one byte, the hook's state; about 3 h with its unit test
and one live arm); idea 1 needs the new symbol and the registry walk (about 6 h). Both keys and their installer prompt
can go in one change or in each ticket; the drafts are in ticket 5534's hand-back (`server/evidence/5534/acceptance.md`).
A live arm for either: c5h-551-a, the copy's own turn-18 save (the human's war list is the `SND_AMERICAREGIONS_*` set,
which has shared `EITHER` songs, 15.6 A3), war by `Teams[0]:DeclareWar(1)` (15.3), the playing track from
`GetSoundInstanceInfo` and the lists from a read-only dump extended from `musicstate.py`.

**15.8.6 Idea 1 built: `[Extras] WarSongsOnly` (ticket 5548, 2026-12-12).** impl-5548 (account B), branch
`task-5548-war-songs-only`, from 22:19 EST. Marks as in 15.
- **Code** `[C]` (source): `proxy/src/proxy_music_state.{h,cpp}`, the section "WarSongsOnly begin" .. "end" (`FilterBlock`,
  `ArmWarSongs`, `PollWarSongs`; `OnAtWarPoll` from `ProxyHook_ICvTeam1_GetAtWarCount` for the `false` call only). The key
  `[Extras] WarSongsOnly`, id 62, `kCatVisual`, default 0 (the owner decides; D255, D169-D173); the installer's page and
  its visual-additions prompt come from the options table's schema, so `patch64.iss` and `options_schema.py` needed no
  edit. Writes: the war list's entries (the kept ones moved to the front in their order), +0x10 (15.8.3's rule), +0x14
  and the end pointer; never the begin, the capacity, the random state (+0x18..+0x2F), the player, the flag, the peace
  list or any byte of the EXE image (D228). Run once per block and war-vector state (the poll compares block, begin and
  end with what it last left: three reads per poll). Guards as 15.8.3, each one vpproxy.log line: layout failures (a
  script's +0x30 not its id, a handle outside the slots or its slot's range, more than 1 in 4 of a list's ids not in the
  map (until 5716, 2026-12-18: a single one; "Ids with no script" below), a walk longer than the map's size (+8, `[I]` until the dump below), list flags not peace 0 / war 1, a vector not whole 8-byte entries or
  above 400, a manager structure not readable) turn the extra off for the session; fewer than 4 kept keeps that list;
  a block or vector not readable or not writable is left alone until it changes. The log line names the list's player
  (number), not the civilization's tag the draft asked for: the proxy has no cheap way to the tag at that point, and
  the live check reads the tag by Lua.
- **Symbol** `[C, gen_table 2026-12-12 22:23 EST, golden copies]`: `pxa_audio_manager` (data, anchor 0x606BAF0)
  carried to 26577625 by `xrefs`, 36 of 36 votes, high; both tables complete (patterns 318/318 OK, symbols 507/507,
  catalogue `d61dad7b7f910cad`, local only, D202). The run also rewrote the shared `table.json` of both builds (the
  "last generated" copy); main's catalogue `e704edf1d5bb14b6` has its own `table-<hash>.json` in both, so no checkout of
  main reads the changed file.
- **First live sight 2026-12-17 `[L]` (ticket 5670 part P, not 5615's arm): the extra turned itself off for the session at
  both of its starts.** The run was c5h-551-b, save S5670LIVE, VP 5.5.1, EXE 26577625, the proxy of task-5670-a + task-5670-p
  (dll_pin 1ce8dcba5), with EnableVisualAdditions = 1 and WarSongsOnly = 1.
  - In both starts the guard of 15.8.6 fired: "war songs only: off for this session: the peace list's entry N: its script id is
    not in the registry's script map; nothing written". N was 28 when the key was switched on live (proxy at 528 s) and 43 at a
    fresh load with the key in the file (31 s). The list is shuffled per start, so N differs.
  - Nothing was written, so no vector change was seen.
  - The cause: a number the soundtrack leaves out ("Ids with no script", next bullet; this line said "not established" until
    2026-12-18). Logs: lead-5670's run folder
    `C:/c5-64bit-work/5670/run/inst-c5h-551-b/p/` (p-B, p-F); summary `proxy/evidence/5670/live-2026-12-17.txt`.
- **Ids with no script (ticket 5716, impl-5716, 2026-12-18).**
  - **What is missing `[C]`** (impl-5716's read of c5h-551-a's install and MODS XML, 2026-12-18 04:50 EST, as 5615 found on
    2026-12-17): of the 88 lists (44 soundtrack tags, peace and war) five have a gap in their numbers: the PEACE lists of AZTEC,
    INCA, IROQUOIS, MAYA and SHOSHONE have 46 scripts numbered up to 47, with no n = 8. Their WAR lists (1..47) are whole.
    Polynesia's `SoundtrackTag` is `Aztec`, so six civilizations are concerned.
  - **Why there is an entry for it:** the count is found by asking for n = 1, 11, 21, ... and back (15.1), so it is 47 with or
    without n = 8, and the fill makes one entry per number without looking at the registry (15.8.1) `[C]`. That the id the
    guard met IS `SONG_AZTEC_PEACE_8`: `[L]` 2026-12-20, named by the live dump (was `[I]`). What spoke for it: 5670's save S5670LIVE is an
    Aztec game (the first civilization in the save's header), both its starts met one, in the peace list, at a place the
    shuffle moves (28, 43).
  - **The rule now `[C]` (source), `[L]` in the unit test and live (2026-12-20, below):** an id that a whole walk of the map does not find has no script
    and plays nothing. A PEACE entry without a script is left out of the set of peace sounds, so a war song that only such an
    entry would share stays. A WAR entry without a script is KEPT: the extra's promise is to drop the songs peace also plays, and
    it shares none; the list then differs from stock's by the shared songs only, and if a lookup ever missed a real song, that
    song is not lost. It is not counted as a song against the minimum of 4. `[I]` What the EXE does when it picks such an entry
    was not looked at; it is stock's behaviour, in peace as before. The line then ends "; entries with no script, which play
    nothing: peace 1 (left out of the comparison), war 0 (kept)".
  - **What still turns the extra off for the session:** more than 1 in 4 of a list's ids not in the map (`kGapShare`; the
    game's own gaps are 1 in 47; an empty map, a wrong map or wrong keys find none or nearly none), and every other layout guard
    as before: a map node, the map's head, the manager, an object slot or a script object not readable; a walk longer than the
    map's size; a handle outside the slots or its slot's range; a script's +0x30 not its id; list flags not 0 and 1; a vector
    that is not whole entries or has more than 400; slots that are not whole. Each has a case in
    `proxy/tests/music_state/music_state_test.cpp`.
  - **Checked 2026-12-18 `[L]` offline** (GAP #47237, 05:21-05:26 EST, head 60d811526, DLL pin 1ce8dcba5): the unit test 140/140
    with the proxy's toolchain and under MSVC x86 ASan; the same test against main's file before 5716 fails in 21 checks, all
    of them 5716's (`server/evidence/5716/failfirst_5716.py`); the release server, proxy and composite build. The live
    run: 2026-12-20, 5615's SLOT, below.
- **Live 2026-12-20 `[L]`: the live arm passed (ticket 5615, also 5716's live check).** impl-5615, desk 0136 SLOT #53055,
  c5h-551-a, VP 5.5.1, EXE 26577625, 0.1b9h2 installed with the server, proxy, helper and composite of c9249b841 (main plus 5549's
  key, off in these arms) and the 64-bit DLL of the pin e90b3913f swapped in.
  - **15.8.2's layout holds on a live game**, seen first with the key off: the script map's size field equals the nodes walked
    (6,581), 13 whole object slots, every entry with a script resolves to an object that carries its own id at +0x30, and every id
    is the hash (15.8.1) of `SONG_<tag>_<PEACE|WAR>_<n>` of its own list.
  - **The entry with no script is `SONG_AZTEC_PEACE_8`**, the only one, in every dump of the Aztec game (places 36 and 31 of two shuffles).
  - **Key off:** no write; the war list stays at 47 songs, 23 of them in the peace list too, before and after 3 wars.
  - **Key on, Polynesia's turn-18 save (AZTEC, the gap):** no refusal, 47 -> 24 songs. **Key on, a new game as Indonesia (no gap):**
    44 -> 26. In both no war entry's sound is in the peace list, before and after 20 wars, and the peace list is unchanged (47, 44).
  - **20 of 20 war starts played a war-only song in both, but it was one song per game** (`NervousTremors`; `Harvest`), so the starts
    prove one entry and the dumps prove the list. The key-off arm's 3 starts were one war-only song too (`A_Wild_Beauty_b`).
  - **Every war of a session starts the same song `[L]`**, and every peace too: the list's second entry. A newly chosen list gets index 0
    (15.8.1) and the next start advances it to 1; the dumps after the wars show index 1 in both lists, and in all three games the
    dumped entry 1 is the song heard, in peace and in war. That is stock's behaviour, with the key off as well; another song comes only when a track has ended.
  - 0 LOUD audio lines; every file back by SHA-256. Verdicts: `server/evidence/5548/acceptance.md`.
- **Status 2026-12-15 (the live arm has run since, the entry above): the offline GAP passed `[L]`.** impl-5548b, desk 0136 GAP #43990/#43993,
  09:07:52-09:10:45 EST (3 min), head 063119a3c = the branch + main 880dd058d (DLL pin 0ad1ec653): the section compiles
  (clang-cl -m32 /W3, VC9 headers); music_state_test 98/98 (37 of 5525 + 61 of 5548) there and under MSVC x86 ASan;
  fail-first: the stand-in fails with 50 FAIL lines, all in the war-songs checks; test_options x86/x64 and ASan 1718/0
  each; schema 41 OK; this branch's release proxy at main's pin builds in 36 s and the 0.1b8h1-cut TEST proxy in 28 s.
  `MIN_CHECKS` is now 98. (The read-only dump and the live arm: 2026-12-20, above.)
  Evidence: `server/evidence/5548/acceptance.md`, `gap-2026-12-15.txt`. The paragraph below is the 2026-12-14 state.
- **Status 2026-12-14 (replaced by the line above for the offline checks): handed back READY-OFFLINE, nothing compiled or run** (MC via MC-B #43408: no desk use at all;
  the desk was held for the beta 9 runs from 2026-12-13 14:2x EST). NOT VERIFIED: the compile of the section, the unit
  test on laid-out fakes (`proxy/tests/music_state/music_state_test.cpp`: the filter on an Indonesia-sized world 26/18/26,
  the index cases, a negative test per guard, the poll on both builds' layouts), its fail-first stand-in
  (`server/evidence/5548/failfirst_5548.py`), the ASan run, `test_options` with id 62, the schema test, both proxy
  builds, the read-only dump (`server/evidence/5548/warsongs_dump.py`, which must confirm 15.8.2's layout on a live game
  BEFORE the first write) and the live arm on c5h-551-a (key off: no write; key on: the war vector holds only war-only
  entries, 20 track starts war-only, 0 LOUD lines). `test_music_state.py`'s `MIN_CHECKS` is a floor of 90, to be set to
  the real count at the first run. The MC places the GAP and the live SLOT as a follow-up; the commands are in the
  runbook (2.6, "WarSongsOnly") and `server/evidence/5548/README.md`. Test-cut note for that follow-up: in the 0.1b8h1
  cut the key's id is 60 (main's is 62), so that cut's server logs one unknown-key warning.

**15.8.7 Idea 2 built: `[Extras] LeaderWarThemeAtWar` (ticket 5549, 2026-12-17).** impl-5549 (account B), branch
`task-5549`, from 20:00 EST. Marks as in 15; nothing new was read in the EXE (the design's chain, 15.8.4, is used as it
stands: its `[C]` is 5534's and 5526's, its effect `[I]` until the live arm).
- **Code** `[C]` (source): `proxy/src/proxy_music_state.{h,cpp}`, the section "LeaderWarThemeAtWar begin" .. "end"
  (`ArmLeaderTheme`, `PollLeaderTheme`, `ReadLeaderTheme`); `OnLeaderThemePoll(answer)` (product only) from
  `ProxyHook_ICvTeam1_GetAtWarCount` for the `false` call, after 5548's `OnAtWarPoll`. The key `[Extras]
  LeaderWarThemeAtWar`, **id 65** (2026-12-20; planned as 64, which 5822's `LeaderScenesKept` took, as 5780's `PackTerrain` took 63), `kCatVisual`, default 0 (the owner decides; D255, D169-D173), live group **A** since 2026-12-21
  (ticket 5924: a change is taken at the music's next poll, live-options.md 5.2; it was E, read once at the first poll), multiplayer "picture only". The
  installer's page and its visual-additions prompt come from the options table's schema (as for 5548): `patch64.iss` and
  `options_schema.py` need no edit.
- **The writes:** the music object's +0x40 = 1 and, since 2026-12-20, its +0x1C = 0 (15.8.8; until then +0x40 was the one write), both in the
  audio system's static object + 0x18, in the EXE's `.data` (D228: no code byte). Nothing else of the EXE or the heap is written; nothing is
  called.
- **The state:** per playlist block (music +0x14) the last answer "at war" (`GetAtWarCount(false) > 0`), up to 32 blocks
  (the oldest forgotten first). A block is known by its address **and its war vector's begin** (block +0x40 + 0x04, a new
  allocation at each fill, 15.8.1): a load that gives a new block the old block's address is still a first sight `[I]`
  (the heap may hand back the same address; both equal at once is not excluded, and then the next rule covers it).
  Rules per poll: first sight = record only; previous 0 and now above 0 = a war began: write when +0x40 is 0 (line "the
  active leader's war theme plays next"), nothing when it is already 1 (line "is due already": the set-up's request or
  an earlier war's not yet played), nothing when the byte is not writable or not readable (line); otherwise record only.
  A block pointer that cannot be read (a game's end) records nothing. A second war while at war (1 -> 2) plays nothing;
  a peace and a new war play it again; a war with a city-state counts (the count includes minors, as the stock switch).
- **Lines** (vpproxy.log, `leader war theme:` prefix): one at the first poll (`on: <build>; ...` or `off: <why>`: the
  options' own reason, e.g. `LeaderWarThemeAtWar: off: EnableVisualAdditions = 0 (default) ...`, an unknown build, or
  `pxa_audio_system` not carried), then one per war begun, naming the answer (`0 -> N`) and the playlist's player.
- **Offline `[C]` (GAP #52954, 2026-12-20 07:45 EST, commit c9249b841, DLL pin e90b3913f; `server/evidence/5549/gap5549.sh`):** `music_state_test` 183 of
  183 with the proxy's toolchain and under MSVC x86 ASan (43 of them the theme's, on both EXE builds' layouts and with the refusals); against
  the product before 5549 (`failfirst_5549.py`) 29 of the 43 fail, no other check; `test_options` 1949 passed on x86, x64 and under ASan; the
  installer page's schema 41 tests; the in-game menu shows the key without any change of its own (`vp64_menu` 154 + 159 checks plain and
  ASan, 62 options; its screen 3309 checks; `options_boot` 239). Server, proxy and composite built.
  The fail-first scripts of 5548 and 5716 had stopped at the link (the test of today calls functions that their old product has not, since
  5670 and since this ticket); each now builds its old product with the test of its own commit.
- **Live arm:** the last arm of 5615's game run, `server/evidence/5549/arm5549.sh` (its head has the order), verdict by `judge5549.py`: three wars
  begun by Lua on a save copy, the playing music entries (`GetSoundInstanceInfo`) read 3 s after each and then until the theme has ended in the
  same war; 5615's arms with the key off are the control.
- **First live run `[L]` (2026-12-20 09:08-09:17 EST, c5h-551-a, EXE 26577625, VP 5.5.1, the build above, START #53055): NOT passed, the theme played in
  2 of 3 wars.** Each war gave one line and one write, and the EXE took the byte each time (+0x40 back at 0 within 0.4 s). Wars 1 and 2:
  `Kamehameha_War` heard 24 s and 22 s after the war began. War 3: no music at all 19 s after it, `Song_of_the_Plains` after 64 s; the theme's file is 202 s
  long. Key off, the same save: no write, the theme in none of 3 wars; in another game (Indonesia) `Gajah_War` in none of 20. No LOUD
  line about the music. The cause, the mend and the second run (12 of 12 wars): 15.8.8.
- **Not covered `[I]`** (the first point is answered by 15.8.8)**:** whether the immediate switch cuts the playing track exactly as stock's war switch does (the
  design's risk); a war declared in an enemy's leader screen (the screen's own test makes the at-war byte 1, so +0x41 is
  not set when it closes and the theme waits for the end of the track then playing, 15.8.4); hot seat (the blocks are
  kept apart, but whether +0x14 follows the active player is not read); a leader without a `_WAR` theme script.


**15.8.8 A sound kept for a resume that never comes: why the theme failed in war 3, and the mend (ticket 5549, 2026-12-20).** impl-5549 (account
B). Read in build 4390913 with Ghidra `[C]`; the fields at the same offsets in 26577625 by three byte patterns (`pxa_theme_byte`,
`pxa_track_start`, `pxa_audio_update`, OK on both builds) and by a read-only probe of a running game `[L]`.
- **A track start (0x6D4DB0) `[C]`.** 0x565780 first says whether a leader's theme is due (+0x40 is its only reader, and it clears it). If one is due and the id
  playing (+0x1C) is another one, then the old track is **kept for a resume** when it is the active leader's other theme, or when it is a song (+0x48 =
  1) that is also in the list now in use (the songs shared by the peace and the war list): +0x24 = its id and the new track is asked for with mode
  1. Otherwise the mode is 0. Mode 2 (+0x43 set, +0x24 not 0) is the resume after a leader screen. 0x4C5620 then stores the new id in +0x1C, its script index in
  +0x20 and the sound in +0x18.
- **The music player (the object at 0x606BB2C, `FMusicManager`; 0x90E1F0 and 0x90DF10) `[C]`:** +0x04 the current sound, +0x0C its script index, **+0x10 the sound kept**,
  +0x14 the kept script's index. Every start takes a new 2D sound object, then **ends the object in +0x10 if there is one, and does not clear
  +0x10**; with mode 1 the old current sound is faded, paused and becomes +0x10; with mode 0 or 2 it is faded out and ended. Only a resume of the same
  script (mode 2) and a full stop (0x90E3D0) set +0x10 to 0.
- **The 2D sound objects come from a pool of 100, last in, first out (0x90AA80) `[C]`.** An object kept once, ended by the next start, goes back to the pool while
  +0x10 still names it. When a later track is given that object, the same start ends it at once: no music, the music object waits 20 s (+0x46, +0x30) and
  starts the next song. This is the picture of war 3 of the first run and of war 12 of the second; the failing start itself, with its object, was not seen live (below).
- **Why this key meets it `[C]`:** stock plays the active leader's theme only as the first track after a start or a load, when nothing is kept. The key
  plays it in the middle of a game: at war 1 the leader's peace theme was still playing (both were listed then), so it was kept, and no resume
  followed. A shared song playing when the war begins gives the same.
- **Not the cause `[C]`:** another reader of +0x40 (there is none); a newer track overruling the theme (there would be no silence); a refusal of the same
  script "so soon" (the theme's script sets no `MinTimeMustNotPlayAgain`; `iMaxNumSimultaneousSameSounds` is 10).
- **The mend:** with the same write +0x1C = 0, when the block's +0x79 is 0 (then 0x6406E0 sets +0x41 and the start follows in this very call). 0 is neither
  theme's id nor in a list, so the start takes mode 0: the old track is faded out, ended and given back, nothing is kept. Both writes are made inside
  the music's own update, on its thread, before the start, so the EXE never sees half of them; +0x1C goes first, and alone it would only mean that the
  next theme keeps nothing. With +0x79 = 1 (a war begun in a leader screen) the track goes on and keeps its id. Before the first write: a known build, the symbols, the three patterns, and the fields in memory
  of the EXE's own image that may be written and not executed; the memory again before each write; any of them wrong: off with one line.
- **Offline `[C]` (GAP #53084, 2026-12-20 09:29-09:36 EST, commit 058c56e40, pin e90b3913f):** `music_state_test` 189 of 189 with the proxy's toolchain and under
  ASan (49 of them the theme's: both writes and nothing else, the id kept with +0x79 = 1, each pattern wrong or not carried, the page read-only or
  executable, on both builds); 35 of them fail against the product before 5549; `test_options` and the schema pass; the proxy builds. After the
  merge of main 0ee94505a (GAP #53305, 11:33-11:36 EST, tables with 551 symbols): the same counts, the three fail-first scripts as required; the merged proxy was not built.
- **The player without the key `[L]` (probe5549.py on 5615's arm, 2026-12-20 09:30 EST, 80 s, three wars):** nothing kept, 91 to 94 of 100 objects free, every
  start plays; object 99 came back 75 s after its first use.
- **Prediction for the second run (`slot5549.sh`, written before it):** the first build: a kept object stays set from war 1 on, and every silent start
  has the new object = the kept one; a silent start with another object would refute this reading. The mended build: nothing kept, 12 of 12 wars
  play the theme, the free objects do not go down, the last theme runs its 202 s and another track follows in the same war. Every second war comes after a 30 s
  longer peace: by this reading the pause makes no difference.
- **Second live run `[L]` (2026-12-20, SLOT #53179, c5h-551-a, EXE 26577625, VP 5.5.1, one save copy for both arms, 12 wars each, one write per war, no LOUD line
  about the music):**
  - *Mended build (10:59-11:19 EST): as predicted.* The probe saw 24 track starts, all of them playing: the theme in **12 of 12 wars**, wars 2 to 12 after
    23 to 60 s of peace; nothing ever kept; 91 to 93 objects free at each war, no fall. The theme of war 12 ended by itself after 202 s and
    `LuxuriantTorpor` followed 20 s later in the same war. By the name in the EXE's own sound list, read in wars 1, 2 and 12: `Kamehameha_War` alone.
  - *First build (10:36-10:53 EST): the fault came back.* War 1: the theme plays and object 98, the peace theme's, is kept, as predicted (both names
    are listed). War 2: the theme. **War 12: no theme, `ColdWaiting` about half a minute after the war began**; the music object's own line a minute into the war says a song
    too. Wars 3 to 11 left no record of their track. **That the failing start had the kept object as its own was not seen live: the probe ended
    after war 1** (it took an object's pool number from the object, which loses it when it is given back; it now reads the pool's table). So the cause is `[C]` by the code, its first half (a kept
    object that stays) `[L]`, and the mend `[L]` by its effect.
  - *Which war fails first:* war 1 cannot (nothing is kept yet when its theme starts); the object kept at war 1 is first given back at the peace after it, so war 2
    is the earliest. From then on it depends on which start happens to get that object, and the interface's sounds take objects from the same pool. Wars 3 and 12 both
    fit; this point was worked out after the runs, it was not part of the prediction.
- **A stock fault beside it `[I]`, `[L]` since 2026-12-20 (15.8.9: shown live in stock):** a war declared in a leader screen changes the list, so the resume need not be of the kept script, and +0x10 can stay set in stock
  too: now and then a song that does not start and 20 s of silence, until the next full stop or kept track.
**15.8.9 The stock fault after a war declared in a leader screen: the live check (ticket 5874, 2026-12-20).** impl-5874 (account B), branch
`task-5874`. Marks as in 15. Nothing new was read in the EXE: the reading under test is 15.8.8's last point. Tools in `server/evidence/5874/`
(README there): `probe5874.py` (5549's probe plus the leader-screen player +0x38, the list in use, the resume id +0x24, +0x43 and the kept
object's place in the pool's free stack), `t5874.lua`, `run5874.sh` (the driver, stock only), `judge5874.py` (the verdict rules, written before
the run, with a self-test).
- **The set-up `[L]`:** c5h-551-a as provisioned (VP 5.5.1 mods form, cp,vp,eui, EXE 26577625, the copy's -ia DLL 5b131612, no patch), a copy of
  the copy's turn-18 save `c5h-c5h-551-a-t0018-085307` (0ba08070..., Polynesia, at peace) as C5874-BASE, hidden through the harness.
- **How a war is declared inside a leader screen without a human `[C]` (the copy's Lua) and `[L]`:** the Lua channel is dead while a leader
  screen is up (it holds CvGame::update), so `T5874.screenwar(p)` opens AI p's screen with `DoBeginDiploWithHuman` and arms a one-shot
  `Events.LocalMachineAppUpdate` listener that, 6 s after `UI.GetLeaderHeadRootUp()` turns true, makes the two calls of the Yes button of the
  screen's war popup (VP's `DeclareWarPopup.lua`, `BUTTONPOPUP_DECLAREWARMOVE` with Option1: `Network.SendChangeWar(team, true)`, then
  `FROM_UI_DIPLO_EVENT_HUMAN_DECLARES_WAR`); EUI's `LeaderHeadRoot.lua` opens that popup from its war button in BNW mode and closes on ESC.
- **The turn-18 save has met nobody `[L]`** (run 1, 2026-12-20 16:31-16:34, START #53630): a war on a met team found none. 15.3's
  `Teams[0]:DeclareWar(1)` worked there because `DeclareWar` does not ask for a meeting.
- **`Team:Meet(team, true)` still opens the first-contact leader screen of each civilization met `[L]`** (run 2, 16:42-16:48, START #53651),
  messages suppressed or not: the next Lua call timed out (the channel was held), ESC closed each screen. The driver now closes every leader
  screen by ESC (the probe tells when one is up) after the meeting and before any stop.
- **Run r3 `[L]` (2026-12-20 17:34-17:56 EST, SLOT START #53703 on DESK OVERRIDE #53702; every step exit 0):** the meeting (Netherlands,
  player 1, and player 2) opened both first-contact screens, ESC closed them; `IsHasMet` true for both before the first war; then three
  cycles of: a song of the peace list playing, the Netherlands' screen opened, the war made inside it by the listener (6.1 s after the
  screen was up, `CanDeclareWar` true, the Yes button's calls, 3 of 3), the screen closed by ESC, 20 song changes by war and peace with
  player 2 by Lua, 12-14 s apart. 64 track reads by `GetSoundInstanceInfo`.
  - **The kept pointer stays after every screen with a war in it, and no resume clears it `[L]`:** objects 94, 98 and 90 kept at the three
    closes, still kept through the next 22, 20 and 20 track starts (to the end of each cycle; each next screen replaced it). The music
    object's resume id (+0x24) was set while each screen was up and 0 after each close, while the player's +0x10 stayed. In the screen the at-war byte went 0 -> 1 and the list to war (15.2), the AI's
    `_War` theme replaced its `_Peace` theme, and the song kept at the screen's opening was never resumed.
  - **Silent starts `[L]`:** 10 of the 75 track starts in the run were silent (no current sound, the music object waiting, `-` from
    `GetSoundInstanceInfo`), all while an object was kept: 9 in cycle 1 (kept 94), 0 in cycle 2 (kept 98), 1 in cycle 3 (kept 90, the first
    start after the close). Each lasted until the next start: 13 to 40 s; the two not cut short by a forced change lasted 19.1 and 20.1 s
    (the 20 s wait, 15.2). Before the first war screen no start was silent (2 of 2 played).
  - **Which object a start was given `[L]` (`fast5874.py`, reads about 1.6 ms apart from 17:42:28 to the end, 514,677 reads):** the take and
    the end happen in one call, so no read sees the current sound equal to the kept one (the judge's rule written before the run asks for
    that and so counts every silent start as "another object": its verdict as written is PART, `run3/judge5874.txt`). What a read sees is
    the free stack's top just before the start (the pool hands out last in, first out, 15.8.8). Of the 50 starts in that window with an
    object kept, **the start was silent exactly when the free stack's top was the kept object: 50 of 50** (49 played, top not the kept one; 1
    silent, top = 90 = the kept one, 17:50:19, 20.1 s; `starts5874.py`, written after the run, `run3/starts5874.txt`). The kept object went
    back on the free stack at 17:50:13, at the screen's close, 6 s before that start.
  - **The free stack holds pool places (0..99), not object pointers `[L]`** (read 17:42 EST): `probe5874.py`'s `kfree` column compared
    pointers and is `-` throughout r3 (fixed the same day); `fast5874.py` reads places.
  - **Two first-contact screens in a row also left an object kept `[L]`:** after the meeting's two screens (no war) object 98 stayed kept with
    no resume pending while the player's own theme played on another object; the 2 starts that followed played. Why the second screen
    did not resume the first's kept track was not read `[I]`.
- **Verdict:** the judge as written says PART (kept with no resume shown, 3 of 3; no row with the current sound equal to the kept one,
  which the code cannot show). With the free stack's top, a rule written after the run, the fault is SHOWN in stock: a war declared in a
  leader screen leaves the kept pointer set, the object goes back to the pool, and the starts given it are silent (10 starts, 13 to 40 s;
  50 of 50 starts classified). How often it bites depends on which sounds take objects from the pool (0 of 20 starts in cycle 2, 9 of 22
  in cycle 1). The 15.8.8 bullet "A stock fault beside it" is `[L]` from here on (it was `[I]`).
- **The mend, proposed (not built; the MC decides first):** in the proxy, from the `GetAtWarCount` hook (the music's own poll on the main
  thread, which runs before each track start of 0x7A1D70, 15.8.3): when the music player's kept pointer (+0x10) is not 0 and its object's
  pool place is on the free stack, write +0x10 = 0, the value a full stop (0x90E3D0) leaves. One data write into the player's heap object,
  no code byte (D228); its place checked as the probe checks it (the player's script index equals the music object's, the objects in the
  pool's table, the stack's entries places below the pool's size, the page writable and not executable). A bugfix key `[Extras]
  FixMusicKeptSound` (kCatBugfix; next free id, 67 at main 6a45e8acb), default on only with the owner's OK (D169-D173). To read before code:
  what the full stop writes beside +0x10 (+0x14, the kept index), and on which thread the pool's take and give-back run.
- **The two reads before the mend (2026-12-20 18:0x-18:3x EST, impl-5874; llvm-objdump of build 4390913, the listing in the work folder only,
  D83) `[C]` unless marked:**
  - *The full stop 0x90E3D0* takes the music player's own lock first: a critical section at player +0x18 (0x813D50 and 0x813D60 call the
    import slots 0x9D63A4 `EnterCriticalSection` and 0x9D63A8 `LeaveCriticalSection`). Under it, when +0x10 is not 0 it asks that sound to
    end (0x90E640 with 1: the sound's byte +0x28 = 1, its stream stopped), then writes **+0x10 = 0 and +0x14 = 0xFFFFFFFF** (the kept script
    index), then ends the current sound (+0x04) the same way or by a fade (0x90EB90) and writes +0x04 = 0. So the mend writes both +0x10
    and +0x14, as the full stop does. That the player locks at all means the EXE reaches it from more than one place under a lock `[I]`.
  - *The pool (2D: the object at 0x606BB84 = the manager + 0x94; 3D: + 0x50):* the take 0x90AA80 pops the free stack's last entry (a pool
    place) and writes it into the object's +0xA0; the give-back 0x90AC70 pushes the object's +0xA0 onto the free stack and writes +0xA0 =
    -1. Neither takes a lock.
  - *Who gives a 2D sound back:* only 0x91FDF0 (slot 4 of the vtable at 0xAA3130, after the source name `...FAObjectPool.h`): it resets
    the object (its slot +0x3C) and calls the give-back on 0x606BB84. It is called through the slot by the reaper 0x91C2A0, which walks a
    list of sounds (the manager's +0xA5C and +0xA6C) and releases each whose +0x28 is set, and by two failure paths of a play (0x90BCAA,
    0x90C047). The reaper runs in the manager's update 0x909900, after the lists' own updates. So "ended" (+0x28) and "given back" are
    one manager update apart: this is why r3 saw object 90 go back at the screen's close and be handed out 6 s later.
  - *The thread of the give-back: main thread on the frame path, others NOT excluded.* 0x909900 is called by 0x8DBC20, which the audio
    system's update 0x446490 calls (from the frame function at 0x4B40BB, main thread, 15.1). It has more callers whose thread was not
    traced: 0x8DBC20 also from 0x5C6B5B, 0x67D168, 0x6A37FF; 0x909900 also from 0x54EBF9 (in 0x54E8D0, after 0x908FB0, behind a byte at
    0xB94398), 0x40AEE8 (in 0x409820) and 0x909C37. The EXE starts threads at 0x82A114 (`CreateThread`, routine 0x82A360, a generic
    thread class) and with `_beginthreadex` (routines 0x7C12A0, 0x7C3BE0, 0x7CB620). Whether any of them reaches 0x909900 is `[open]`.
  - *Does the track start take the same lock? Yes `[C]` (2026-12-20 18:4x EST):* the player's play entry 0x90E1F0 enters the critical
    section at player +0x18 at its start and leaves it on each of its returns; it writes +0x10 itself (0x90E298) and through 0x90DF10, whose
    only caller is 0x90E1F0 (0x90E302): +0x10 = the old current sound (0x90DF9B, the keep of mode 1) and +0x10 = 0 with +0x14 = -1
    (0x90E043). The full stop 0x90E3D0 takes the same lock. Callers of 0x90E1F0: 0x635322, 0x63534B, 0x8DB78E; of 0x90E3D0: 0x635302.
    So every writer of the kept pointer found holds the player's lock; a whole-listing search for other writers was not made `[open]`.
    The pool's give-back (0x90AC70) is not under it.
  - *The mend as decided (MC-B, 2026-12-20, after these reads):* from the GetAtWarCount hook, `TryEnterCriticalSection` on player +0x18
    (never a wait: a busy lock means nothing this poll, about 1 s later again), the critical section's fields checked first (DebugInfo a
    readable pointer or -1, LockCount, RecursionCount plausible; any doubt: off with one line); under the lock +0x10 = 0 and +0x14 =
    0xFFFFFFFF only when the kept object's +0xA0 is -1 and its pool place is on the free stack (the pool only read). `[Extras]
    FixMusicKeptSound`, table default 1 since 2026-12-21 (the owner's D433, ticket 5905; it was 0 until then: the last bullet of 15.8.9).
  - *The mend as built (impl-5874, 2026-12-20; offline only until the GAP and the live run):* `proxy/src/proxy_music_state.{h,cpp}`, the
    section "FixMusicKeptSound begin .. end"; called from the GetAtWarCount hook after LeaderWarThemeAtWar's poll (`OnKeptSoundPoll`, armed
    once at the first poll from `[Extras] FixMusicKeptSound`, id 67, kCatBugfix, live group E; A since 2026-12-21, ticket 5924: a change is
    taken at the next poll, live-options.md 5.2). Each poll: the player from
    `pxa_music_player`; nothing kept, or the kept object's +0xA0 not -1: nothing (as the game). +0xA0 = -1: its place (its index in the
    pool's table, `pxa_sound_pool` +0x04) must be on the free stack (+0x14/+0x18), else one line per kept object and nothing written. Then
    the lock's fields (DebugInfo -1 or a block whose +0x04 points back at the lock; LockCount -0x100000..0x10000; RecursionCount
    0..0x10000; else off for the session, one line), held by this thread: nothing; `TryEnterCriticalSection` false: nothing (a count);
    under the lock everything again, the fields committed `PAGE_READWRITE`, then +0x10 = 0, +0x14 = -1, one line, `LeaveCriticalSection`.
    The arm checks the build, the two data symbols, the two statics in the EXE's image and four patterns (`VP_MUSIC_KEPT_PATTERNS`: the
    full stop, the music's calls of stop and start with `[pxa_music_player]`, the pool's take, a take on `pxa_sound_pool`), all OK on
    both builds `[C]` (gen_table 2026-12-20, 367 of 367 patterns on each). **Build 26577625 needs two hand answers** (`pxa_player_stop`,
    `pxa_pool_take`: the matcher's only candidates, low confidence because the bodies have look-alikes; both checked byte for byte
    against the stop and take patterns): they are in `C:/c5-64bit-work/5874/exe-builds/26577625/hand-review.tsv` and must be copied into
    the shared tables' `hand-review.tsv` when this merges (runbook 1.14), else gen_table refuses 26577625 with 4 BAD patterns.
    Unit test `proxy/tests/music_state` (the `kept` checks, 56); fail-first `server/evidence/5874/failfirst_5874.py`.
  - *The offline proof (GAP 2026-12-20 18:30-18:51 EST, 66074bc23) `[C]`:* `music_state_test` 245/245 under clang-cl -m32 and under MSVC
    ASan (the 56 `kept` checks include: another thread holding the player's lock means no write and no wait; this thread holding it
    means no write; each of six layout faults turns the mend off); `failfirst_5874.py`: the stand-in fails 44 checks, all `kept`, the
    real file passes; 5548's, 5549's and 5716's fail-first runs unchanged; test_options 1987/1987; the proxy builds and carries the
    mend. The live run (`server/evidence/5874/slot5874.sh`, judged by `judgemend5874.py`, written before it): the next point.
  - *The live check (SLOT 2026-12-20 18:54-19:33 EST, START #53775 under DESK OVERRIDE #53770; the programs of 66074bc23 on c5h-551-a,
    installer 0.1b9h2 over VP 5.5.1's release DLL, EXE 26577625, `FixMusicKeptSound = 1`; `slot5874.sh`, evidence `mend1/` to `mend3/`)
    `[L]`:* **verdict FAIL (cleared, forgot, loud), judge as written (run 3).** Runs 1 and 2 are VOID: the driver's check that
    `fast5874.py` had started looked for rows in `fast.tsv`, which it writes buffered, so the three war cycles were skipped (prime only, 2
    leader screens each; fixed for run 3: the process alive after 3 s). Run 3: 5 leader screens, 3 with a war declared in them, 73 track
    starts, 0 boxes; the copy put back by hash after each run.
    - The mend armed (its "on" line at 33.8 s) and forgot once (124.5 s: place 95, 0 from the free stack's top, the lock busy at 0 polls
      before). Of 4 episodes of the kept object given back, 1 was cleared, 11.3 s after its first give-back; 3 never were (runs 1 and 2: 1 of
      1 not cleared each).
    - **Why a ~1 Hz poll misses `[L]`:** the kept object's place stays on the free stack only for short spells, 0.03 to 1.27 s (`fast.tsv`,
      10 spells of places 98, 95 and 93), because the pool hands out last in, first out: the place just given back is the next one any 2D
      sound takes. The object is then live again for that sound (+0xA0 = its place), the mend's condition (+0xA0 = -1) no longer holds, and
      it may go back and be taken again several times while the player still keeps it. The one clear came 0.37 s into a spell (84.39 to
      84.76 s). The GetAtWarCount poll runs about once a second (the music state lines: 25 calls in 33 s), so most spells pass between
      two polls. Whether polls that did land in a spell were refused as this thread's own lock is not known: the counters are not logged
      `[open]`.
    - **0 silent of 73 starts says nothing about the mend `[L]`:** `starts5874.py` on run 3: of the 52 starts with an object kept, none had
      the kept place at the free stack's top just before it (the trigger of every silent start in r3), so the fault's case did not come at
      a start. In r3 it came at 10 of 75.
    - **Two counting faults in `judgemend5874.py` (found after the run; the judge left as written, MC-B):** "forgot" also counts the "on"
      line, which contains "the player forgets it" (2 counted, 1 real); "loud" counts ticket 5785's boot line "log writer: ... 16 KB of it
      for LOUD lines", present in every run of this proxy and not a LOUD line. Neither changes the verdict: "cleared" fails on its own.
    - **Why the 3 were not cleared, from the logs only (2026-12-20 19:5x EST, no run) `[L]` unless marked:** (1) "place not on the free
      stack": never; the mend logs that once per kept object and no run has the line. (2) Lock busy: 0 busy polls before the one forget
      (its line); after it not logged. (3) This thread holding the lock: silent by design, not logged, not excluded. (4) +0xA0 not -1 at
      the poll: the episodes are not one give-back but many short spells: the kept place goes on the free stack and is taken again by
      the next 2D sound (at track starts often after about 30 ms), again and again while the player keeps it. At the free stack's top
      (`fast.tsv` reads the top two places) place 93 had 25 spells, 3.25 s in all, longest 1.10 s; 97: 24 spells, 4.18 s, longest
      1.27 s; 95: 4, 2.55 s; 98: 4, 0.49 s. GetAtWarCount ran about once a second (13-15 calls between the 14 s music state lines), so
      some polls should have met a spell by chance; that none forgot points to the poll sitting at a fixed point of the frame that the
      spells (give-back in the manager's reaper, retake on the next play) never reach, or to (3) `[I]`. Telling these apart needs the
      counters in the log.
    - **The loud line** is ticket 5785's boot line "log writer: thread N takes the log's lines from here (queue 64 KB, 16 KB of it for
      LOUD lines)": not a LOUD line; 0 real LOUD lines in vpproxy.log and server.log in all three runs.
    - What would hold: *corrected 2026-12-20 (impl-5874b, next bullet); it said `[I]` "the write must come at the moment the fault bites
      or at the give-back itself, not on a 1 Hz poll", and left open whether the hook runs right before each start.* The hook does run
      right before every in-game track start while no leader screen is up `[C]`, and the orphaned state lasts from one start to the next,
      so a condition on that state (not on the short spells of the pool) is met at the poll before the start it would spoil.
- **The reads for the second mend (impl-5874b, 2026-12-20 19:4x-19:5x EST; llvm-objdump of build 4390913, the listing and the read
  scripts in `C:/c5-64bit-work/5874/` and `.../5874/b/` only, D83) `[C]` unless marked:**
  - *Every reader and writer of the player's +0x10 and +0x14.* The player is a heap object reached only through the static pointer
    0x606BB2C; that pointer is read at 24 sites (0x5276F0, 0x5BE82A, 0x60152D, 0x601554, 0x635186..0x635327, 0x652C3C/60, 0x7BA7AD/C3,
    0x8DB762, 0x8DB7A2, 0x8DB7DF, 0x9065BE, 0x90836A/79, 0x90B096, 0x90CAA8/B7, 0x90E705, 0x90E763) and written by its creation
    (0x906172/7A) and the shutdown (0x90CAD1). The player has no vtable: none of its 14 methods' addresses appears as a dword in
    `.rdata`, `.data` or any other non-code section. Every site tests it for 0, calls a method, or reads +0x0C (0x63532D) or the byte +0x01 (0x90837F).
    The methods' bodies (0x90DF10..0x90E557) hold the only +0x10/+0x14 accesses:

    | function | what it does with +0x10 / +0x14 | lock | called from |
    |---|---|---|---|
    | 0x90DF10 (the keep step; only caller 0x90E1F0) | if +0x10: end it (0x90E640 with 1); **+0x14 = -1**; then, mode 1 and the old current alive (+0x28 = 0): +0x10 = old current, +0x14 = its script's +0x04 (only when its +0xA4 is not 0); otherwise **+0x10 left as it was** | held by the caller | the play |
    | 0x90E1F0 (the play) | mode 2 and the index == +0x14: resume +0x10 (its vtable +0x0C), +0x14 = -1, +0x10 = 0; the only reader of +0x14 | entered | 0x8DB78E (in game, from 0x4C5620 <- 0x6D4DB0 <- 0x7A1D70), 0x635322/0x63534B (the loading screen's handler 0x635170, mode 0), 0x437FF0 (the front end's music on 0xC957AC, mode 0) |
    | 0x90E3D0 (the full stop) | end +0x10, +0x10 = 0, +0x14 = -1 | entered | 0x635302 (loading screen) |
    | 0x90E490 (the enable) | end +0x10, +0x10 = 0, +0x14 = -1 | none | 0x90B09C (the manager's set-up) |
    | 0x90E020 (a reset) and 0x90E1A0 (the destructor, ends with DeleteCriticalSection through 0x813D40) | the same | none | 0x90CAB2/0x90CAC3 (the manager's shutdown) |
    | 0x90E160 (the constructor, InitializeCriticalSection through 0x813D30) | +0x10 = 0, +0x14 = -1 | none | the creation |

    The player's other methods do not touch them: 0x90E320 (a sound going away: clears **+0x04 only**, under the lock; called by the
    manager's 0x906580, which 0x91FBB0, slot +0x28 of the 2D sound's vtable 0xAA3130, calls), 0x90E350 (stop the current one when its
    script matches), 0x90E500 (is a script playing), 0x90DFC0 (fades), 0x90E060/0x90E0E0 (+0x30..+0x38, the ducking). **So the EXE
    never ends or forgets a kept sound when its object goes away: 0x90E320 looks at +0x04, never at +0x10.** This is the stock fault's
    root.
  - *Threads.* The in-game writers run in the music object's tick: the frame function -> 0x446490 -> 0x796C70 -> 0x615830 -> 0x7A1D70 ->
    0x6D4DB0 (15.1, 15.2), the main thread. The loading screen's handler is an event callback (registered at 0x5A09CF and 0x6B764F;
    its string 0xA3F0C0 is `LOADING_SCREEN_DAWN_OF_M...`) and the front end's music is called from the App (0x422D28): main thread `[I]`.
    The unlocked writers run only at the manager's set-up and shutdown `[I]` (their callers), not while a game polls the music.
  - *The hook precedes every in-game start.* 0x6D4DB0's only caller is 0x7A1D70, which always calls the war test 0x6406E0 first
    (0x7A1D94, then the start at 0x7A1E11); 0x6406E0 calls `GetAtWarCount(false)` (0x640750, the proxy's hook) whenever the active team is
    not -1 and the music object's +0x38 is -1 (no leader screen), else `IsAtWar` (0x64076B). 0x4C5620 (the only path to the player's play
    in game) has one caller, 0x6D4F13. So with no leader screen up, the hook runs on the same thread right before each in-game track start;
    the timer (+0x2C, 1.0 s) only sets how often the tick runs between starts. The hook is never reached while the player's lock is held
    by this thread (0x7A1D70 calls no player method before 0x6406E0).
  - *The orphaned state, by the code.* +0x10 set with +0x14 = -1 arises only in 0x90DF10, after its first step has ended the object
    in +0x10 (0x90E640 with 1: the object's +0x28 = 1, a stream of type 2/3 stopped); the one other way, a keep whose object's +0xA4 is 0
    (or whose script's +0x04 is -1), does not occur for the player's sounds: every one is played by 0x90BB70, which returns 0 when the id
    has no script (0x90BBBA) and otherwise sets the object's +0x50 and **+0xA4 = the script** (0x91FB10 at 0x90BC21) `[C]`; that a script's
    +0x04 is its index (never -1) is `[I]` (0x90E397 compares it with the play's script index). Once +0x14 is -1 no resume of +0x10 can
    happen: the resume needs mode 2 and the start's script index equal to +0x14, and the only in-game caller with mode 2 (0x4C5620)
    returns before the play when the id's index is -1 (0x4C5654). The state lasts until the next start (which ends the object again at
    0x90DF20 whatever it is by then), a full stop or a new keep.
  - *The music object's resume id +0x24* (not the player's: player +0x24 is inside its CRITICAL_SECTION, the OwningThread field).
    Writers: the constructor 0x43D790 (0x43D7D5), the game set-up 0x526B30 (0x526B5C), 0x565780 (= 0 at 0x5659BC, when a leader theme is
    due), 0x6D4DB0 (= +0x1C at 0x6D4EF3 when the old track is kept, mode 1; = 0 at 0x6D4E04 when +0x43 is set, mode 2). Reader: 0x6D4DB0
    (0x6D4DF6). +0x43 ("resume after a screen") is set with +0x38 = -1 and +0x41/+0x42/+0x44 = 1 only by the screen's close handler 0x60F250
    (an event callback, registered at 0x6C4BB7 and 0x79D877) and cleared after each start (0x6D4F1E). A search by field offset over
    the whole listing is not exact for an object without a vtable (other objects have +0x24 and +0x43 too); these are the music object's
    methods found. **The player never reads the music object's +0x24:** a mode-2 start whose script is not the player's +0x14 plays the
    song anew. +0x24 can stay set long after the orphaning: a keep outside a screen (15.8.8's case, a leader theme over a shared song)
    followed by a mode-0 start leaves +0x10 orphaned with +0x24 still set until the next screen closes.
  - *A re-taken object.* The give-back's caller 0x91FDF0 (slot +0x10 of the 2D vtable 0xAA3130) first calls the object's slot +0x3C
    (0x9199B0 -> 0x90E780, then slot +0x04 = 0x91F9E0 -> the base reset 0x90F6D0): **+0x28 = 0** (0x90F708), +0x04 = 4, +0x4C = 0 (the
    stream), +0x1C = -1, +0x48 released, and +0xA4 = 0, +0xA8 = the default; then 0x90AC70 pushes the place and writes +0xA0 = -1. The take
    0x90AA80 writes only **+0xA0 = the place** (it grows the pool to 2n + 1 through 0x90A950 when the free stack is empty: the pool of
    100 is not fixed). The play then sets +0x50/+0xA4. Nothing else clears +0x28: only the reset writes it to 0 (the other writers in
    0x90E640..0x90FF64 write 1). So a stale end (0x90DF20) of an object that is free sets +0x28 = 1 on it, and the next sound of any kind
    given that place is ended before it plays `[C]` for the code, `[I]` for the effect (not seen live: r3 watched only the music); a
    stale end of an object another sound holds ends that sound `[C]`/`[I]` likewise.
- **The second mend's design (impl-5874b, 2026-12-20; proposed to MC-B, no code before MC-B's go):**
  - *Condition:* under the player's lock (TryEnterCriticalSection, as built), **+0x10 != 0 and +0x14 == 0xFFFFFFFF**: the orphaned state in
    the player's own terms. Then +0x10 = 0 (and +0x14 = -1 again), one line. The pool is not read for the decision. "Screen closed" holds
    at every poll by construction (the hook is reached only with +0x38 = -1); "no resume pending" is +0x14 = -1, the player's own test.
    The music object's +0x24 is not a condition: the player does not consult it, and requiring it would miss 15.8.8's case. One sanity
    guard: +0x10 equal to the current sound +0x04 with +0x04 alive (+0x28 = 0) is left alone with one line (the code never makes it).
  - *When it acts:* at the first poll after the orphaning start (the close's mode-2 start, or any start that does not re-keep), about
    1 s later and in any case before the next in-game start. Starts made while a screen is up are not preceded by the hook; a screen
    opened within that second keeps the stock behaviour `[I]`.
  - *Risk 1, a leaked pool place:* excluded by the code: the object in the orphaned state was ended by the player in the start that made
    +0x14 = -1, the reaper releases ended sounds without asking the player, and the player holds no count on it. Residual `[I]`: a keep
    with a script whose +0x04 is -1 would leave a live paused object with +0x14 = -1; stock would end it at the next start, the mend would
    forget it and it would stay paused (a leak of one place until the game ends). Not reachable by the read above; shown by the counters'
    `live` count (a forget of an object whose +0x28 is 0 and whose +0xA0 is not -1).
    **Corrected 2026-12-20 after the live check (next bullets; replaces "the forgotten object is still ended or free when the mend
    sees it, so `live` stays 0"):** the orphaned object goes back to the pool at once and other 2D sounds take and give it back every
    half second or so; all 4 forgets of the live check were of an object then held by another sound (`retaken 1, live 1`) `[L]`. So
    `live` cannot tell risk 1's residual from a re-taken object, and it is no error sign. The mend only drops the player's pointer: it
    never ends, pauses or frees the object, so the other sound plays on (stock's next start would end it).
  - *Risk 2, forgetting a sound the EXE means to resume:* excluded by the code: with +0x14 = -1 the player cannot resume +0x10 (the
    resume compares the start's script index with +0x14; no in-game start has index -1); a later mode-2 start plays the song anew with
    or without the mend.
  - *Counters line, one per kept sound let go* (the player's +0x10 seen = X at a poll and later not X, or forgotten by the mend):
    `music kept sound: let go of 0x<X> by <the mend | the EXE: cleared | the EXE: another kept | no player> after <s> s: polls N, resumable N,
    orphaned N, saw free N, retaken N, busy N, own lock N, changed N, unwritable N, live N`. resumable = polls with +0x14 != -1; orphaned =
    polls with +0x14 = -1; saw free = X's +0xA0 = -1; retaken = X's +0xA0 a place while orphaned (another sound holds it: the case where
    stock's next start ends that sound); live = forgotten while X's +0x28 = 0 and +0xA0 a place (risk 1's residual or a re-taken object:
    the two cannot be told apart by the object alone). Per episode; each line also carries the session's count of forgets.
  - *The arm:* as built (known build, `pxa_music_player`, the stop pattern, the lock's fields). MC-B's decision (2026-12-20): the pool
    reads go, with `pxa_sound_pool`, `pxa_pool_take` and `pxa_take_call` (removed from `exebuild/symbols/proxy.tsv`; `saw free` and
    `retaken` come from X's own +0xA0 and +0x28); no new pattern for 0x90DF10 or 0x90E27C (`pxa_player_stop` pins the layout). Build
    26577625 now needs one hand answer, `pxa_player_stop` (in `C:/c5-64bit-work/5874/b/exe-builds/26577625/hand-review.tsv`, local
    only, D202; it goes into the shared tables at the merge, runbook 1.14).
  - *The recorded rows against the condition (2026-12-20, before code, MC-B's check):* no row of run3 or mend1-3 has the player's +0x14
    (probe5874.py's `resume` column is the music object's +0x24 != 0; fast5874.py reads player +0x04 and +0x10 only), so the condition
    cannot be shown on the field itself. What they show `[L]`: the music object's +0x24 is set in every row with a leader screen up (34
    of 34 in run3) and in no row without one (0 of 248 over the four runs); every track start in fast.tsv either keeps the old current
    sound (run3 2, mend3 4: the screens' openings) or leaves the kept pointer unchanged (47 and 48; mend3 also 21 with nothing kept);
    none cleared it. By the code each "unchanged" start wrote +0x14 = -1 `[C]`. The probe's `keptlive` is not usable here: a paused kept
    sound fails its "alive" test (0 in 17 of the 34 screen rows of run3). The live run measures +0x14 directly (next bullet).
  - *The second mend as built (impl-5874b, 2026-12-20, branch task-5874; offline only):* `proxy/src/proxy_music_state.{h,cpp}`, the
    section "FixMusicKeptSound begin .. end", `PollKeptSound(now)` as designed above, the let-go line as above, totals in
    `ReadKeptSound()`. Offline `[C]` (no desk place: one compile each, seconds, while the owner played; tables of this catalogue by
    gen_table in `C:/c5-64bit-work/5874/b/exe-builds`, 365 of 365 patterns, 562 of 562 symbols on each build): `music_state_test`
    254/254 with the proxy's toolchain and under MSVC x86 ASan (67 `kept` checks: +0x14 != -1 never written, also with the object back
    in the pool; orphaned with the object ended, free, another sound's, or the ended current sound: +0x10 = 0 and +0x14 = -1 only; the
    live current sound left alone; the lock busy or this thread's: no write; read-only fields; the EXE's own let-go (cleared, another,
    the same object kept anew, no player); the totals; the lock's layout; the refusals); `failfirst_5874.py`: the stand-in fails 55
    checks, all `kept`, the real file passes; `syntax5874.py` OK. Not yet run: test_options, the earlier fail-first scripts, the
    builds (the GAP). The GAP of 2026-12-20 20:35-20:53 EST (desk #53812) ran them all green at 620b6399a (`server/evidence/5874/README.md`).
  - *The second mend's live check (impl-5874b, 2026-12-20 20:57-21:49 EST, SLOT #53822; `[L]` c5h-551-a, EXE 26577625, installer 0.1b9h2
    over VP 5.5.1's release DLL with the programs of 620b6399a; one save, the same steps twice: prime, three wars declared inside the
    Netherlands' leader screen, 20 forced song changes after each):* launch 1 `FixMusicKeptSound = 0`, launch 2 `= 1`. Evidence
    `server/evidence/5874/slot-b0/`, `slot-b1/` (rows, the proxy's lines, the judge's output, `closes5874b.txt`).
    - *Stock (launch 1):* 76 track starts, **6 silent** (15 to 37 s each); in fast5874's rows 66 orphaning starts and **7 starts handed
      the kept place while it was kept and orphaned** (the fault's case; the two files' clocks are not matched start by start). The kept sound stays orphaned for
      the rest of the session (93 from 83 s, 95 from 887 s). Right after an orphaning the old object goes back to the pool and is taken
      and given back by other 2D sounds every half second or so (fast rows: the place goes on and off the free stack's top).
    - *A leader screen with a war declared inside it, both launches alike:* the screen's open keeps the old sound (+0x14 = its script, the
      music object's +0x24 set); about 6 s later the war, declared inside the screen, starts a war track, and that start orphans the
      kept sound (+0x14 = -1) while the screen is still up with +0x24 set (25 and 26 probe rows). So inside such a screen the EXE itself
      already gives up the resume: with +0x14 = -1 the close cannot resume (the resume needs the start's index = +0x14; 0x4C5620
      returns before the play on -1, `[C]` by the code; live, launch 1's closes resumed nothing).
    - *Mend (launch 2):* 73 starts, **0 silent**, **0 triggers**; 4 orphaning starts, 4 let-go lines "by the mend", each with "retaken
      1, live 1": when the hook came, the orphaned object was already in use by another 2D sound (+0xA0 a place, +0x28 = 0), not ended
      or free as the design assumed; dropping the pointer is still the point (stock, the next start ends whatever object holds it:
      the new song, or that other sound). Three were forgotten at the screen's close, 9.7 to 10.1 s after the orphaning start; the
      fourth (the load's first-contact screens) at the hook just before the next start, inside one 1.6 ms fast-row gap.
    - *What the player hears at the close of each war screen, launch 1 against launch 2:* the same. The next track start came
      at the same delay after the close (12.03 s, 0.00 s, 0.00 s in both) and played at once in all six; the only difference at the
      close is the kept pointer (the orphan in launch 1, none in launch 2). The difference is later: launch 1's silent starts.
      (`closes5874b.py`, written after the run; probe seconds from each launch's own start)

      | War screen | Launch | Open, close (s) | Kept in the screen, +0x14 | Kept after the close | Next start after the close | Plays within 2 s | Music again |
      |---|---|---|---|---|---|---|---|
      | 1 | 1 (key 0) | 76.7, 91.8 | 93; 189 then -1 | 93 (orphan) | +12.03 s | yes | at once |
      | 1 | 2 (key 1) | 77.5, 93.3 | 93; 160 then -1 | none | +12.03 s | yes | at once |
      | 2 | 1 | 476.8, 492.6 | 90; 189 then -1 | 90 (orphan) | +0.00 s | yes | at once |
      | 2 | 2 | 479.7, 495.8 | 91; 160 then -1 | none | +0.00 s | yes | at once |
      | 3 | 1 | 880.7, 897.5 | 95; 189 then -1 | 95 (orphan) | +0.00 s | yes | at once |
      | 3 | 2 | 888.1, 903.9 | 96; 160 then -1 | none | +0.00 s | yes | at once |

      Whole launches: launch 1 76 starts, 6 silent; launch 2 73 starts, 0 silent.
    - *The judge as written (`judge5874b.py`, before the run):* **VERDICT FAIL** (c2 stock, loud stock, c2 mend, in time mend, c3 mend,
      loud mend). The causes: c2 counts the in-screen orphaning above, the EXE's own act and identical in both launches; loud counts
      ticket 5785's boot line, whose real text is "... 16 KB of it for LOUD lines; ticket 5785)" while the judge skipped only "for LOUD
      lines)" (a judge fault: no other LOUD line in either launch, server.log none); in time counts the fourth forget above; c3 demanded
      "live 0", the wrong assumption above. Read after the run, not a verdict (MC-B's order to report both): c2 limited to keeps (kidx -1
      right after a keep start) 0 and 0; 5785's line skipped by its real text, 0 LOUD lines; every orphaned sound forgotten no later
      than the next start (by the proxy's let-go line at the start's moment); 4 let-go lines for 4 orphanings. On that reading every
      check holds. Whether the item is met is the MC's judgement.
  - *Default on, 2026-12-21* `[C]` (ticket 5905, the owner's D433 "yes, ship FixMusicKeptSound on by default"): the table's default
    is 1 (`options/src/vp64_options.cpp`, `kApprovedDefaults` in `options/tests/test_options.cpp`), so a `VP64Options.ini` without
    the key, or with it only on a `;` line as the default file writes it, has the mend on; a file that says `FixMusicKeptSound = 0`
    keeps 0, and `EnableBugfixes = 0` still turns it off. No release had the key before (5874 merged 2026-12-20 22:09 EST, after
    0.1b9h3), so the first release with the mend ships it on. The installer's page starts the box ticked unless the player's file or
    the release's option set says 0 (`OptLoad` in `tools/installer/patch64.iss`). The proxy's own test (`music_state_test.cpp`) passes
    the key's state to `ArmKeptSound` directly and did not depend on the table's default; nothing in it changed.
