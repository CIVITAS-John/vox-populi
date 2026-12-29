// srv_options.h - the server's view of the patch's options file (one-off 9042, decisions D89 and D88). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The server never looks for the file itself: it reads the file server.cfg names as options_file=<UTF-8 path> (the
// proxy writes that line at every mode=on boot; run_server.py --options PATH for direct runs). Without the line every
// option is at its default. The renderer runs inside the server and reads its options here, for example epic 3400:
//   const int radius = SrvOptions().BakedTileCameraRadius();  // -1 = keep the whole map baked (D88)
// Loader, rules and the list of options: options/include/vp64_options.h; players' description: docs/OPTIONS.md.
#pragma once
#include "vp64_options.h"

class ICvGameContext1;   // ticket 5670: AtDllSafePoint's context (no DLL header here: the renderer includes this file)

// Called once by srv_main.cpp after server.log is open, before the DLL is loaded (direct and remote mode). Logs the
// file, every warning and every value ("options: ...").
void SrvOptionsLoad();
// The values in force (the defaults until SrvOptionsLoad has run). Read-only after start-up: any thread.
const Vp64Opt::Options& SrvOptions();

// Ticket 5668 (D426 step 3; design: research/07-architecture-decisions/architect-2026-12-16-launcher-and-live-options.md
// 4.1; what was built: research/06-tooling-and-workflows/live-options.md section 3): the options of a running game. After
// its start the server never reads the file: it takes values only from the proxy's message (vp_wire.h kRt_Options, a post
// on the core channel; options/include/vp64_ini_writer.h's format). OnMessage keeps the newest revision; each side takes
// it at its own point, so a value never changes under a running piece of work:
//   - the DLL's thread at its next safe point, before the next ICvGame1::Update (remote mode: SrvRt::EnterUpdate; direct
//     mode: the core thread in srv_main.cpp), with the game turn in the log line;
//   - the render thread before its next NEW frame (srv_render_host.cpp DrawFrame; a redraw of the same frame id keeps the
//     revision it was drawn with), with the frame id in the log line: a renderer change belongs to one frame (D242).
// Revision -1 = the values of the server's own start read (SrvOptions()). SrvOptions() stays the start values; the
// consumers that act on a live value are moved over by tickets 5670 and 5671 (the DLL thread's: srv_live_apply.h).
namespace SrvLiveOptions
{
// Any thread (the post handler: never touches the DLL, rule R1). Decodes the message and keeps it when its revision is
// newer than the last one; the log names the revision and what changed. via: who sent it ("the proxy", the test hook).
// Ticket 5732: the newest revision a second time = a game is about to be started or loaded (proxy_options.cpp
// LoadBeginsPost, before ICvGame1::Init or ::Read is forwarded): nothing changes now; the options that count from the next
// load (render/srv_live_handover.h LiveNextLoad) are taken with the new game's map. An older revision is dropped as before.
// One message at a time (a lock of its own): callable from two channels' threads at once; the caller holds no lock that
// SrvLog, RenderOffer or the DLL's thread may wait for.
void OnMessage(const unsigned char* p, size_t n, const char* via);
bool DllDue();                        // a revision, or a held or retried consumer (5670), waits for the DLL's thread
// The DLL's thread, before ICvGame1::Update: takes a waiting revision and hands it to the apply step (srv_live_apply.h,
// ticket 5670), which calls the changed options' consumers; ctx = the DLL's game context (NULL: not known)
void AtDllSafePoint(int turn, ICvGameContext1* ctx);
void AtRenderFrame(long long frameId);   // the render thread, before a frame's draw: a new frame takes a waiting revision
// Ticket 5670 (the network hold, live-options.md 5.1): the DLL's thread, before every top-level ICvGame1::Update (before
// DllDue is asked): asks the DLL's pregame whether a network game runs (isNetworkMultiplayerGame; hot seat is one machine
// and is not held) at most once a second, and at once when a revision waits. While one runs, OnMessage keeps every option
// that is not picture-only at the value of the revision before (one LOUD line); when it has ended, the held values take
// effect as a revision of their own (the DLL's next safe point, the renderer's next frame).
void NoteNetworkGame(ICvGameContext1* ctx);
bool NetworkGame();   // a network game runs (as last asked; false before the first ask). Any thread
// Ticket 5819: the same for the renderer (srv_render_options.cpp, as RenderOffer: the render test programs link it without
// srv_options.cpp). NoteNetworkGame sets it at each change. Any thread
void RenderSetNetworkGame(bool on);
bool RenderNetworkGame();
// The values in force on each side and their revision (-1 = the start read). Each only on its own thread.
const Vp64Opt::Options& Dll(int* revision);
const Vp64Opt::Options& Render(int* revision, long long* fromFrame);
// The render half lives in render/srv_render_options.cpp (a render unit: the render test programs link it without this
// file): OnMessage hands each new revision to it here (any thread).
void RenderOffer(const Vp64Opt::Options& o, int revision);
// TEST ONLY (direct mode, run_server.py --options-live-test): server.cfg options_live_test=<turn>:<Key>=<value>[,...] makes
// the next revision with those values at the first call with that game turn or later, as a message from "the test hook";
// one LOUD line. Called by the direct mode's turn loop on its main thread between Updates; nothing when the key is absent.
void TestHookAtTurn(int turn);
}  // namespace SrvLiveOptions
