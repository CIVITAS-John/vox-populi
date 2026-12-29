// srv_crossings.h - ticket 5604: the count of Lua calls the service threads have served, for the render thread.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The count is the one server-report.txt prints (srv_remote_lua.cpp, kRt_LuaCall): nothing is added to a call's path. The
// remote half hands its address over before the renderer starts; without one (the offline players, the test hosts) the
// count reads 0 and no Lua call is ever seen. An aligned 32-bit read is whole on x64; the count may wrap.
#pragma once

namespace srvrender {

inline const volatile long*& LuaCallsSlot()
{
	static const volatile long* s_p = nullptr;
	return s_p;
}
inline long LuaCallsServed() { return LuaCallsSlot() ? *LuaCallsSlot() : 0; }

}  // namespace srvrender
