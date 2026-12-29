// srv_models_early.h - the early open of the model library (ticket 5948). Written 2026-12-22 for this repository
// (GPL-3.0-or-later); research/05-graphics-composition/fog-of-war.md 5.4. No D3D and no DLL header here.
//
// Until the library is open the EXE draws the resources, improvements and cities itself, over the server's clouds. The open
// takes seconds and used to begin at the first load. Now it begins when the engine hands the server its game database, about
// 1 s after the server's start, from a copy of that database, and the load takes it over.
//
// Who owns the early layer (srv_models_scene.cpp EarlyOpen):
//   from EarlyOpenBegin on   the early worker alone, below normal priority. The render side does not know the layer.
//   the load's first poll    hands the load's database to the worker and raises it to normal priority (EarlyOpen::give); a
//                            worker that has ended by then is joined and a new one compares the tables. Still the worker's.
//   EarlyOpen::done          the worker's last write to the layer and its status is before it, the thread then ends.
//   the next poll            the polling thread (the render thread or its frame job, never both) moves the layer into the
//                            module (openDone) and joins the thread. From here all is as with an open begun at the load.
// The library stays for the server's life, as before: a game left for the menu and another one loaded use the same one. An
// early open whose player never loads is held until the server ends.
// Same tables: the early library is used. Other tables: it is dropped (already at the next model file when it still runs) and
// the library opened again from the load's database, once. Early open failed: one line, then the open at the load as before.
// The worker never waits for a load: it ends when its open ends. The load's wait has the bounds it had
// (render_models_open_stall_ms, render_models_open_max_ms), counted from the load.
// C5_RENDER_MODELS_EARLY_OPEN=0 in the environment: DIAGNOSTIC, no early open (to compare the two).
#pragma once
#include <functional>
#include <string>

namespace srvmodels {

// True when an early open would begin now: a module with server-drawn models is configured, none was begun yet.
bool EarlyOpenWanted();
// Begins it on a worker of its own from the database copy dbPath, a file nobody writes again. check (may be empty) runs on
// the worker first; false = the copy is not whole: no early open, one line. False: not begun. Any thread.
typedef std::function<bool(const std::wstring& dbPath, std::string& why)> EarlyDbCheck;
bool EarlyOpenBegin(const std::wstring& dbPath, EarlyDbCheck check);
// The server ends: an open no load has taken stops at the next model file. Does not wait for it.
void EarlyOpenStop();

}  // namespace srvmodels
