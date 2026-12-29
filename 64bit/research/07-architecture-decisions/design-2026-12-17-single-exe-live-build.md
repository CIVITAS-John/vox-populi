# A live build from one installed EXE: validate it, locate the symbols, refuse the other builds (design, ticket 5703)

Ticket 5703 (p5; the fork's issue #104), written 2026-12-17 17:43-17:56 EST by impl-5703 (account B) on branch
`task-5703` from main ecafc2359. **A design: no product code, no build, no game run.** Inputs: source reading of
`tools/exebuild/`, `tools/export/cleanbuild.py`, `exebuild/include/`, `proxy/src/proxy_session.cpp`,
`render/include/c5r/shaders/shadersection.h`; the knowledge base (`research/02-exe-internals/exe-build-table.md`,
`new-exe-build-26577625.md`); and three read-only scratch scripts run on the workstation's golden copies of both DX11
EXEs (`F:/c5-64bit-work/golden/civ5-steam-build4390913-ws`, `...-build26577625-ws`) and compared with the local tables
(`C:/c5-64bit-work/exe-builds/<build>/table.json`, generated 2026-12-12 22:2x, catalogue `d61dad7b7f910cad`). The
scripts print counts and symbol names only; they are kept outside git (`C:/c5-64bit-work/scratch-5703/`).

Marks: `[C]` read in the code named; `[L]` measured by this ticket on the golden copies, 2026-12-17; `[I]` inferred or
proposed. **No address of build 26577625 is written here, and none of the local hand answers** (D202).

## 1. Result

- **A single-build live build is possible for both EXE builds without publishing build 26577625's table or any hand
  answer** (the checkout's catalogue is the one the local tables were made from, `d61dad7b7f910cad`): the build locates every catalogue symbol in the one installed EXE from data that
  is already the committed kind (import names, the anchor build's section layout, short byte patterns written with
  symbol names, D263), requires every symbol found exactly once and every run-time guard pattern OK, and compiles the
  other known builds as unsupported. The product already refuses a known build whose table is incomplete (ticket 0588's
  path) [C].
- **Today's committed data already locates 250 of 507 symbols and all 1,417 shader rows in one EXE, with 0 wrong**
  (section 3) [L]: 216 symbols by the 318 run-time patterns used as scan signatures plus import names, 34 shader
  symbols and every blob of the create-site array by the `.shader` section's shift. The other 257 symbols (code 144,
  data 108, vtable 4, rdata 1; 242 of them in the product areas) need new locator rows, written once by the project
  on the workstation with both EXEs and tested there against both local tables.
- **The server comes first and needs little** (section 4.5): 7 data symbols of one block and the blob column of the
  shader array. With those located, a public checkout builds a live `VP64Server.exe` for either build from one EXE.
- **Cost**: 5.5 to 8 agent-days in five work steps (section 7), no machine time beyond the workstation's golden copies.
- **Decision for the owner** (section 8): whether the export may carry the larger set of locator patterns (about 240
  rows more than the 318 of today, bytes common to both builds, no address of the new build) as D263 interoperability
  data. Recommendation: yes.

## 2. What the table step needs today, per EXE build [C]

| Input | Build 4390913 (the anchor) | Build 26577625 |
|---|---|---|
| Generator | `gen_table.py --identity --old <EXE>`: the committed anchors are this build's VAs; the EXE only checks each anchor's section and the 318 patterns | `gen_table.py --old <EXE 4390913> --new <EXE 26577625> --steam-build 26577625`: every symbol carried from the old bytes by `addr_match` (byte windows, callers' vote, xrefs, vtable entries, section shift for shaders, imports by name), then the patterns checked |
| Hand answers | none | `<exe_tables>/26577625/hand-review.tsv`, local only (D202): 37 of 507 symbols at confidence `hand` in the 2026-12-12 table (444 high, 26 medium) |
| The other EXE | not needed | **the 4390913 EXE is required**: the matcher reads its bytes |
| Result | `table.json`, `complete` true | `table.json`, `complete` only with the hand answers |

And around the generator:
- `cleanbuild.py` refuses unless one `--exe` per known build is given (`identify_exes`: "the build needs an address
  table for every known EXE build") [C, lines 171-185].
- `emit_header.py` refuses (exit 2) when a known build has no table for the checkout's catalogue [C]; the header holds
  `kVpExeSymVa[build][sym]` and `kVpExeBuildComplete[build]` for every build of `VPEXE_KNOWN_BUILDS`.
- At run time a known build whose compiled-in table is not complete is **refused already**: the proxy's
  `ExeBuildSupported` is `(VpExeBuildProductReady || VP64_DEV_READY_BUILD) && VpExeBuildSupported`, and
  `VpExeBuildSupported` is `kVpExeBuildComplete[build] != 0`; a known build that is not supported takes ticket 0588's
  path (named, the stock 32-bit DLL, one popup per build) [C, `proxy/src/proxy_session.cpp`; behaviour
  `new-exe-build-26577625.md` B.4, C]. The compositor checks `VpExeBuildSupported` too [C, `shell_composite.cpp`]. The
  server's shader section parse fails loud on a known build whose array is missing or has a cell not carried [C,
  `shadersection.h`].

So a holder of only the 4390913 EXE is two small changes away (accept one `--exe`, let the emitter leave the other
build out). A holder of only the 26577625 EXE, which is every Steam install since 2026-11-19, has no route: the carry
needs the old EXE, and its result needs the hand answers.

## 3. Measured: what one EXE yields from today's committed data [L, 2026-12-17, golden copies, catalogue d61dad7b7f910cad]

Method (scratch `locate.py`, `shaders.py`): no old EXE, no table as input.
1. Import slots by name (`gen_table.find_import`).
2. The 318 rows of the files in `exebuild/patterns.txt` as scan signatures over `.text`: literal bytes literal, `??`
   and the freed rel32 after a literal E8/E9 as wildcards, `R(sym)` as four wildcard bytes until `sym` is known and its
   value after that, `C(sym)` checked against `sym`'s value once known. A row with exactly one hit gives its own symbol
   (the address of the hit), each `R()` operand (the four bytes read) and each `C()` target (the rel32 followed).
   Repeated to a fixed point.
3. Shaders: shift = the installed EXE's `.shader` RVA minus the anchor build's; each committed anchor plus the shift
   must hold `DXBC` with the container size the array's row names.
4. Compared with the local table of the same build.

| | build 4390913 | build 26577625 |
|---|---|---|
| pattern rows with exactly one hit in the whole file (operands free) | 155 of 318 | 155 of 318 |
| symbols located by steps 1-2 (4 rounds) | 216 (iat 4, code 167, data 32, rdata 13) | 216 (iat 4, code 167, data 32, rdata 13) |
| of them equal to the local table | 216, 0 wrong, 0 conflicts | 216, 0 wrong, 0 conflicts |
| hand-answered symbols among them | - | 6 of 37 |
| shader symbols by the shift, equal to the table | 34 of 34 | 34 of 34 |
| create-site rows with a DXBC of the row's size at anchor + shift, equal to the table's blob column | 1,417 of 1,417 | 1,417 of 1,417 |
| not located | 257 (code 144, data 108, vtable 4, rdata 1) and the array's code and data columns | the same 257, the same columns |

Not located, per area (both builds alike): proxy 24 of 82, shell 211 of 403 (its 34 shaders are located), server 7
of 7, tools 15 of 15; render's one symbol is the array, whose blob column is located. The product areas therefore need
242 new locators (proxy 24, shell 211, server 7); the `tools` area's 15 serve test tools only. The run-time patterns
were written as guards at a known address, not as search signatures: 163 of them hit more than once, which is why the
coverage stops at 216.

## 4. Design

### 4.1 Identify and validate the installed EXE [I]

`cleanbuild.py --exe <the one DX11 EXE>` (one or more; today exactly one per known build):
1. **Identity.** PE TimeDateStamp and SizeOfImage against `tools/exebuild/builds.py` (unchanged rule; the file size is
   information only). An unknown header stops the build: `cleanbuild: FAILED: <path>: not a DX11 EXE of a build the
   patch knows (4390913, 26577625)`.
2. **Table.** Anchor build: `--identity` as today. Any other known build: the new **locate** mode (4.2) when the
   anchor EXE is not given, today's carry when it is (the project's own builds keep the carry and the hand answers,
   which stay the reference).
3. **Validation.** The locate run must be complete: every catalogue symbol of the product areas located exactly once,
   every cell the product reads located, and all run-time guard patterns OK at the located addresses (the same
   `check_patterns` as today). Anything less refuses with exit 4 and the names, never a partial table. Optional, see
   section 8: a committed SHA-256 per build of the reviewed table's (name, VA) list for the committed catalogue; a
   located table that hashes equal is "equal to the reviewed table", one that differs is refused; with a changed
   catalogue (a contributor's new symbol) the hash cannot apply and the build says "located, not compared".
4. **Record.** The build lists the builds it has complete tables for in `build.json` (`exe_builds`) and in the pack
   manifest's `built` object, and every report's `[system]` block says `EXE tables: <builds> (<identity|located|
   carried>)`, like the `DLL build: local` mark of BUILDING.md section 4.

### 4.2 Locate mode: kinds of locator [I]

`gen_table.py --locate --exe <EXE> --steam-build N` writes the same `table.json` (format 1, `mode: located`, method per
symbol) into `<exe_tables>/N/`, local only as today. A symbol is located by the first locator that applies:

| Locator | For | Committed data it reads | New data needed |
|---|---|---|---|
| import name | `iat` | the note `DLL!Function` | none |
| section shift | `shader`, the array's blob column | the anchor VA and the row's size and stage | the anchor build's `.shader` RVA in `builds.py` (a header fact like SizeOfImage) |
| pattern scan | `code`, `data` and `rdata` reached by a pattern's site or operand | the pattern rows | none for 216 symbols; new rows for the rest |
| relative | data in a block (`lt_*`, block +0x134 to +0x2AC), a field next to a located one | a locator row `X(sym, "rel", "base=<sym>+0x<k>")`, valid only when k is equal in both builds | the rows |
| vtable by reference | `vtable` | the pattern of the store in the constructor (`R(vtbl)`) | the rows |

Rules for the rows: written with symbol names exactly as today's patterns (`R()`, `C()`, `??`); the scan requires one
hit; a test on the workstation (with both golden EXEs and both local tables) requires each row to hit once in each known
build at the table's value. A row whose offset or bytes differ between the builds is not a locator (it would carry data
of the new build): such a symbol keeps a hand answer and, until a common locator is found, the locate mode leaves it
unresolved and refuses. The 6 hand-answered symbols already located show that common locators exist for that class; the
look-alike class (section 17 of `exe-build-table.md`) needs `C()` targets in its rows, which the scan already honours.

Writing the rows: a generator on the workstation proposes, for each symbol not yet located, the shortest masked window
from the symbol (or from a located caller or neighbour at an offset equal in both builds) that is unique in both
`.text` sections, relocations written as `R(sym)` or `??`, rel32 as `C(sym)` or freed. The residue is written by hand
with the reasoning in `exe-build-table.md` (the anchor VA only). New catalogue rows after this work must come with a
locator; a test fails on a product symbol without one.

The `tools` area (15 symbols, test tools only) and the array's code and data columns are left out of the completeness
rule for a located build (4.5): no product module reads the located build's create function, create site or handle
global [C: `shadersection.cpp` keeps them as `exe*` fields; outside the tests only the 4390913 terms are read, in
`render/src/terrainsets/validate.cpp`].

### 4.3 What a single-build binary ships and refuses [I]

- **Ships**: the release set of BUILDING.md section 1 built for the builds in `exe_builds`; the emitter writes VAs of 0
  and `kVpExeBuildComplete` 0 for every other known build (`emit_header.py --builds <list>`; without the option it keeps
  today's rule, every known build).
- **Refuses**, at run time: a known build not in `exe_builds` takes ticket 0588's existing path (the proxy starts the
  stock 32-bit DLL; one popup per build; the report names the build). Its text for this case: "This copy of the 64-bit
  patch was built for Steam build <list> only; the installed game is build <N>." An unknown build is refused as today.
  No new run-time code path, so D118 holds as it does now.
- **Refuses**, at build time: an unknown EXE, an incomplete locate run, a BAD pattern, or (with the optional hash) a
  located table that differs from the reviewed one.

### 4.4 Where the decisions stay as they are [C]

`VpExeBuildProductReady` (the project's flag that a build passed its live smokes) is unchanged: a single-build mode
cannot make a build the project has not verified supported. A third build from Steam is refused by every build until
the project adds it to `vp_exe_build.h` and `builds.py`; the locators then make its table faster to produce (the carry
plus the locate run agreeing is a stronger check than either alone).

### 4.5 Server first [I]

The server reads 7 `data` symbols (`server.tsv`, the live-terrain block, used by `srv_liveterrain_exefield.cpp`) and the
shader array [C]. The array's blob column is located already (section 3). The 7 are one block at fixed offsets
(+0x134 to +0x2AC), so one block locator and six relative rows locate them; `lt_ginv`'s hand answer rests on the same
offset assumption, live-checked on 26577625 [C, by `exe-build-table.md` 13.3]. With the server's parse asking only for
the blob column of a located build, a public checkout builds a live `VP64Server.exe` from either EXE and pairs it with a
release's proxy, helper and compositor; the manifest's `files` hash of the server is rewritten and the build marked local
as for the DLL in BUILDING.md section 4 [I: the pairing also needs the same IPC protocol, layout and schema hashes, which
a server built at the release's commit has; `ipc/PROTOCOL.md` 7.2].

## 5. The rules [C for what the rules say; I for the reading]

| Rule | How the design keeps it |
|---|---|
| D83, with D263's named exception | Committed and exported: symbol names, 4390913 anchors (already exported), the anchor build's `.shader` RVA (a header fact), and short byte patterns written with symbol names that the build uses to find the same functions in a player's EXE: D263's words. Every locator row consists of bytes common to both builds. No EXE file, no section dump, no decompiler output. The volume grows from 318 rows to about 560; D263 said the exact list is in the owner's reading package before publication, so the new rows go to the owner the same way (section 8). |
| D202 | The 26577625 table, its hand answers and `review.tsv` stay local on the project's machines. A developer's located table is written on the developer's machine from the developer's own EXE, under `exe_tables`, and is git-ignored as today. No 26577625 VA is committed, posted or exported. The optional table hash is not a table. |
| D218 | Unchanged: the only published 26577625 values stay upstream's own header's. |
| D228 | Nothing writes code: the table feeds the same reads, import slots, vtable pointers and `.data` writes as today. The extras behind "Full EXE Optimizations" keep their own build-table checks. |
| D332, D356 | Public texts (BUILDING.md, the reply) say only what is measured, name no test-instance setup and make no claim of legal status. |
| D95 | The reply draft carries no internal ids or names. |

## 6. Routes considered and not taken

- **Publish build 26577625's table with each release, with a SHA-256** (the author's first suggestion). Cheapest
  (about one agent-day) and the same class of fact D263 already exports for 4390913, but it is exactly what D202 keeps
  local, and the hand answers would leave with it. Only on the owner's explicit word.
- **Download the 2014 EXE through Steam's own depot download** so that a developer has both EXEs. Still needs the hand
  answers; untested here whether that copy matches; not taken.
- **Hashed windows of the old EXE** (commit SHA-256 of the matcher's masked windows instead of the bytes, so the carry
  runs without the old EXE). Reproduces the matcher, not the hand answers; about 80 million hashes per run in Python;
  a hash of EXE bytes is a new kind of published data. Not taken.
- **The server takes its 7 VAs from the official proxy over IPC.** Works for server-only changes but ties a developer's
  server to the release's proxy message and does nothing for proxy changes. Section 4.5 reaches the same result
  without it.

## 7. Cost and work steps [I, agent-days on account B, workstation only]

| Step | What | Days |
|---|---|---|
| S1 single-build mode | `cleanbuild.py` takes one `--exe`; `emit_header.py --builds`; `exe_builds` in build.json, manifest and reports; the 0588 popup text for a build left out; tests (tools/exebuild, tools/export, proxy rt_tests on a fake image) | 1 |
| S2 locate mode | `gen_table.py --locate`: imports, section shift with the DXBC check, the pattern fixed point, relative rows, uniqueness and completeness, the optional hash; tests that it equals both local tables | 1.5 |
| S3 server first | the live-terrain block locator and six relative rows; the shader parse asks only for the blob column on a located build; a public-layout build of the server from each golden EXE alone | 0.5-1 |
| S4 the remaining locators | the proposal generator and its review: proxy 24 and shell 211 symbols (3 vtables and most of the 31 hand-answered symbols not yet located are among them); tests on both builds | 2-4 |
| S5 texts and export | BUILDING.md sections 1, 3 and 5 (section 9), the owner's reading list of the new rows, `exe-build-table.md` | 0.5 |

Total 5.5 to 8. S1 and S3 can ship before S4: S1 helps a holder of the 4390913 EXE at once, S1 to S3 give the server
for both builds. Ongoing: every new catalogue symbol carries a locator (minutes each, in the carrier's own work).

## 8. Recommendation and the owner's decision

For the MC: file S1 to S5 as one small epic or five tickets at p5 (S1 and S3 first); answer #104 with the draft of the
merge request once the owner has answered below.

For the owner (one question): may the exported source carry, as D263 interoperability data, about 240 more short
locator patterns (bytes common to both EXE builds, written with symbol names, no address of build 26577625), and per EXE
build one SHA-256 of the reviewed address table, so that a public checkout can build the live server, proxy and
compositor for the one installed EXE and refuse the other builds? Recommendation: yes; the build-26577625 table and its
hand answers stay local (D202). Without the yes, S1 and S3 can still go ahead only for what today's committed data
covers: the 4390913 build, and the server's shader blobs.

## 9. Proposal for BUILDING.md (sections 1 and 5; to be written when S1 to S4 land, not before)

Section 1, the bullet list "From your own copy of the game" becomes:

> - `CivilizationV_DX11.exe` of the game build you play: Steam build 26577625 (the update of 2026-11-19) or Steam build
>   4390913 (the 2014 EXE). The build identifies it by its PE header, finds every EXE address the patch uses in it
>   from the symbol catalogue and the byte patterns in this source (`exebuild/`), checks that each is found exactly
>   once and that every run-time check pattern matches, and writes the address table into the output folder. Nothing
>   of the EXE is copied. The binaries support only the builds whose EXE you gave (`exe_builds` in `build.json`); on
>   any other game build the patch stays off and says which build it was built for. Give both EXEs (`--exe` twice) to
>   build for both.
> - `Civ5DebugDatabase.db` with Vox Populi active (unchanged).

Section 3, the command: `--exe "<path>\CivilizationV_DX11.exe"` once, `--hand-review` gone from the example (it stays
an option for builds the locators do not cover yet).

Section 5, the two last bullets become one:

> - The patch's binaries support the game builds whose EXE was given to the build. Release builds support both known
>   builds. A game build the patch does not know (a future Steam update) is refused by every build until the patch adds
>   it.
