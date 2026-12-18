// Optional x64 game DLL contract for a single serialized, engine-backed Lua thread.
#pragma once
struct lua_State;

struct PortableLuaV1
{
	// Use an ordinary Lua error unless the binding has a different failure contract.
	enum Failure { Raise, NilAndError, IgnoreWhenClosed };
	struct Binding { const char* name; Failure failure; };
	const char* threadName;
	const Binding* bindings;
	unsigned count;

	// Nonblocking and recursive. Return the live CreateLuaThread pointer under a lease.
	// Null with no lease means busy; null with a lease means closed. Release on the same thread.
	lua_State* (*tryAcquire)(void** lease);
	void (*release)(void* lease);
};

// Optional export: extern "C" __declspec(dllexport) const PortableLuaV1* DllGetPortableLuaV1();
// All descriptor storage must remain valid until DLL unload.
typedef const PortableLuaV1* (*GetPortableLuaV1)();
