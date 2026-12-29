// proxy_bgsave.h - the post-turn autosave compressed in the background (ticket 5641, epic 5628 child C9, inventory row
// R1; ticket 5032's way (b1), research/08-performance/saves-off-the-game-thread.md 4 and 6a; this ticket's KB file
// research/08-performance/mt-ai-c9.md). Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// Adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta (source zip SHA-256 ef3800a1...,
// research/08-performance/multithreaded-ai-port.md section 1): runtime/64bit/proxy/src/steam_autosave_trace.h (the import
// slots and their wrappers), steam_background_capture.h (the save's capture), steam_background_job.h (the job, its child
// process and the atomic replacement). What VP64 changed is listed in mt-ai-c9.md section 2.
//
// What it does, with the key on ([Performance] BackgroundAutosave, ticket 5645, off by default; the environment variable
// VP64_BACKGROUND_AUTOSAVE of a test wins: 1 or on, hold, anything else off):
//   1. The DLL's post-turn AutoSave(false, true) (AutoSave_Post_<turn>) is served by the EXE on its game-core thread
//      inside a Scope. In it, zlib1.dll!deflateInit_ (an import slot of the EXE, a data write, D228) passes level 0
//      instead of the game's level for the save file's stream only, so the EXE writes a valid stored save (the body
//      about its own size) at a fraction of the deflate's cost.
//   2. After the EXE has closed the file, a job thread of the proxy starts the server's worker (VP64Server.exe
//      --stored-save-repack IN OUT, srv_save_repack.h) on two inherited handles: it re-deflates the body exactly as the
//      game does and checks it. The job then renames the result over the stored file (atomic, POSIX semantics where
//      the system has them), keeping the file's last-write time. The final file equals the stock save byte for byte.
//   3. The file is always a whole save that loads: the stored one until the rename, the final one after it. A job that
//      fails, times out, is cancelled or finds the file changed leaves the stored file (larger, still valid; one line).
//   4. The EXE's own file calls on that path wait for the job (bounded): a CreateFileW/A, _wfopen/fopen, MoveFileW or
//      DeleteFileW/A of the pending file waits until the job ends, so the game never reads or overwrites the file while
//      it is being replaced; after 15 s the job is cancelled and the call goes on (the stored file stays).
//      A stored save whose own writes took longer than the compression it saves (a drive without write caching, ticket 5765)
//      is the session's last: the later ones go the stock way, one line says so.
//   5. At the session's end (SetDLLIFace(NULL)) Drain waits for a running job (bounded), then every slot is given back.
//      A process that ends during a job (a quit without that call, a crash) kills the worker with its job object; the
//      stored file stays; the next session removes the orphaned temporary files (~vp64bg-<pid>-<n>.tmp).
// Multiplayer (network or hot seat) always runs stock: the hook asks the DLL's pregame before each scope.
#pragma once
#include <windows.h>
#include <stddef.h>
#include <string>
#include <vector>

namespace ProxyBgSave
{
// The key: 0 off (default), 1 on, 2 hold (tests only: the save is written stored and never recompressed). The variable is read
// once; without it the option set last (SetOption) decides.
int Key();
// [Performance] BackgroundAutosave as the boot read it (proxy_bgsave_hook.cpp, before each Key()).
void SetOption(bool on);

// What the proxy gives the module once (the product: proxy_bgsave_hook.cpp; the offline test: its host).
struct Host
{
	std::wstring worker;                // VP64Server.exe (the verb --stored-save-repack)
	std::vector<std::wstring> folders;  // the autosave folders, full paths ending in a backslash
	HMODULE image;                      // the image whose import slots are written (the EXE)
	Host() : image(NULL) {}
};

// Once per session (the first post-turn autosave with the key on): checks the worker (a --probe run), removes orphaned
// temporary files in the folders, writes the import slots. True when background autosaves are on. A later call returns
// the first call's answer until Uninstall. `line` gets one line for the log.
bool Configure(const Host& host, char* line, size_t cap);
bool Enabled();

// Around the EXE's serving of AutoSave on its thread. active = post-turn, not initial, not multiplayer, key on,
// Configure true. A nested or inactive scope does nothing.
class Scope
{
public:
	explicit Scope(bool active);
	~Scope();

private:
	void* m_save;
	Scope(const Scope&);
	Scope& operator=(const Scope&);
};

// The session's end: waits up to ms for a running job (a job still running then is cancelled and its worker ended), then
// gives every slot its previous value back if it still holds the wrapper and waits (up to 500 ms) for calls still in a
// wrapper. One line into `line`. After it, Configure installs again.
void Uninstall(DWORD ms, char* line, size_t cap);
// DLL_PROCESS_DETACH (loader lock): the slots back if still installed; no waiting.
void OnUnload();
// "background autosave: <state>; saves N, stored N, published N, kept N, ..."
void CountersLine(char* out, size_t cap);

// ---- for the offline tests (proxy/tests/bgsave/); the product calls none of these ----------------------------------
namespace Test
{
// The key as the test sets it (-1 = read the environment as the product does). Before Configure.
void SetKey(int key);
// How long an EXE file call waits for the job on its file (the product: 15000 ms).
void SetWaitMs(DWORD ms);
// Waits until no job is pending (ms), true if none is.
bool WaitIdle(DWORD ms);
// The counters, for checks.
struct Counters
{
	long scopes, stored, published, kept, busy, waits, waitTimeouts, cancelled, orphansRemoved, childFails;
	long waitMsTotal, waitMsMax, lastJobMs, lastChildMs;
	long slowStock, lastWriteMs, maxWriteMs;   // ticket 5765
};
void Get(Counters& c);
// The rule on a stored save's write time: us spent in its file calls, its size. True = too slow; limitMs gets the limit.
bool WriteTooSlow(unsigned __int64 us, unsigned __int64 storedBytes, DWORD* limitMs);
// After Configure: what the wrappers call in place of kernel32's CreateFileW, WriteFile and CloseHandle (NULL = as it is),
// so that a test can be a slow drive (ticket 5765). Give the real exports back before Uninstall: it writes what is set here
// into the import slots.
void SetFileCalls(void* create, void* write, void* close);
// The last job's outcome text ("published" or the reason it was kept).
void LastOutcome(char* out, size_t cap);
}  // namespace Test
}  // namespace ProxyBgSave
