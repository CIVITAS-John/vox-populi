// join_guard_standin.cpp - ticket 5836: the EXE's side of the host's settings of a network game (the net init info), as a
// stand-in for test_join_guard.py. Hand-written; no EXE code (D83): the steps are the knowledge base's description
// (research/03-dll-engine-boundary/upstream-13894-mp-mods-menu.md 4.2 and 4.3): CreateNetInitInfo and a wrapper per call, Read on
// the stream of the message with its answer DROPPED. Not here: Commit, which reads the game's database (the world sizes),
// and the stand-in has none; the hook's Commit is in join_guard_unit.cpp and in the live runs (server/evidence/5836).
//
// The stand-in loads the BUILT proxy as the EXE does (DllGetGameContext boots the real 64-bit server with the real DLL),
// hands it a fake engine utility, lets the DLL write its own settings (ICvNetInitInfo1::Write: what a host on the same
// patch sends) and makes a base-game host's out of them: the base game's DLL writes its advanced start points before the
// game mode and no table of known players (mode -1 in a new game, flag byte 0).
//
//   join_guard_standin.exe <proxy dll> <lua dir> <case> <eight slots: SetDLLIFace CreateNetInitInfo GetNetInitInfo
//                          DestroyNetInitInfo GetPreGame | Read Write | setGameStarted> <netMessageDebugLog slot>
//
// Cases: same    the DLL's own settings twice, in the room and with the game started: nothing may happen
//        room    a base-game host's, again at once, again after 5.5 s (another room), then the DLL's own; the game goes on
//        start   the game started (setGameStarted, as the EXE does at a launch), then a base-game host's: the end
// Exit code 0 after an orderly shutdown; 1 a failure of the stand-in; 7 a call returned that must not; 9 an unexpected
// slot of the engine utility; otherwise the proxy's own end (3).
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdexcept>
#include <string>
#include <vector>

static int Fail(int code, const char* why)
{
	printf("standin: FAIL: %s\n", why);
	return code;
}

// ---- the fake engine utility ----------------------------------------------------------------------------------------
enum { kSlots = 320 };
static void* g_vtable[kSlots];
struct FakeEngine
{
	void** vtable;
	long refs;
	unsigned char pad[248];
};
static FakeEngine g_engine;
static void* __stdcall QueryInterface(void* self, GUID)
{
	++static_cast<FakeEngine*>(self)->refs;
	return self;
}
static void __stdcall Destroy(void* self) { --static_cast<FakeEngine*>(self)->refs; }
static void __fastcall NetLog(void*, void*, const std::string*) {}
template <int N> struct Unexpected
{
	static void __stdcall Call(void*)
	{
		printf("standin: FAIL: the engine utility's slot %d was called (not expected)\n", N);
		ExitProcess(9);
	}
};
template <int N> struct Fill
{
	static void Do()
	{
		g_vtable[N] = reinterpret_cast<void*>(&Unexpected<N>::Call);
		Fill<N - 1>::Do();
	}
};
template <> struct Fill<-1>
{
	static void Do() {}
};

// ---- the EXE's stream: FDataStream.h's virtual order; a read past the end throws ------------------------------------
class ExeStream
{
public:
	ExeStream() : m_pos(0) {}
	explicit ExeStream(const std::vector<char>& d) : m_d(d), m_pos(0) {}
	virtual ~ExeStream() {}
	virtual unsigned int ReadIt(unsigned int n, void* buf)
	{
		if (n > m_d.size() - m_pos) throw std::runtime_error("the EXE's ReadIt: read past the end");
		if (n) memcpy(buf, &m_d[m_pos], n);
		m_pos += n;
		return n;
	}
	virtual unsigned int WriteIt(unsigned int n, const void* buf)
	{
		const char* p = static_cast<const char*>(buf);
		m_d.insert(m_d.end(), p, p + n);
		return n;
	}
	virtual void Skip(unsigned int n) { m_pos += n; }
	virtual void Rewind() { m_pos = 0; }
	virtual bool AtEnd() const { return m_pos >= m_d.size(); }
	virtual void FastFwd() { m_pos = (unsigned int)m_d.size(); }
	virtual unsigned int GetBytesUsed() const { return (unsigned int)m_d.size(); }
	virtual unsigned int GetPosition() const { return m_pos; }
	virtual void SetPosition(unsigned int p) { m_pos = p; }
	virtual void Truncate() {}
	virtual void Flush() {}
	virtual unsigned int GetEOF() const { return (unsigned int)m_d.size(); }
	virtual unsigned int GetSizeLeft() const { return (unsigned int)m_d.size() - m_pos; }
	virtual void CopyToMem(void*) {}
	virtual void RaiseException(std::exception& e) const { throw e; }
	virtual void Init(int, const void*, bool) {}
	virtual void Uninit() {}
	std::vector<char> m_d;
	unsigned int m_pos;
};

// ---- the game context through its vtable (DLLCALL: __stdcall, `this` the first stack argument) ----------------------
static void* g_ctx;
static int g_s[9];
enum { sSetIFace, sCreate, sGet, sDestroy, sPreGame, sRead, sWrite, sStarted, sNetLog };
static void* Slot(void* o, int s) { return (*reinterpret_cast<void***>(o))[g_s[s]]; }
typedef bool(__stdcall* BoolPtrFn)(void*, void*);
typedef unsigned int(__stdcall* UIntFn)(void*);
typedef void*(__stdcall* GetFn)(void*, unsigned int);
typedef void(__stdcall* VoidUIntFn)(void*, unsigned int);
typedef void*(__stdcall* PtrFn)(void*);
typedef void(__stdcall* VoidBoolFn)(void*, bool);
typedef void(__stdcall* VoidFn)(void*);
static void Release(void* o) { (*reinterpret_cast<VoidFn**>(o))[1](o); }   // ICvUnknown::Destroy

static std::vector<char> Own()   // what a host on this patch sends
{
	const unsigned int id = ((UIntFn)Slot(g_ctx, sCreate))(g_ctx);
	void* info = ((GetFn)Slot(g_ctx, sGet))(g_ctx, id);
	ExeStream s;
	const bool ok = ((BoolPtrFn)Slot(info, sWrite))(info, &s);
	Release(info);
	((VoidUIntFn)Slot(g_ctx, sDestroy))(g_ctx, id);
	printf("exe: the DLL's own settings: Write -> %d, %u bytes\n", (int)ok, (unsigned)s.m_d.size());
	return s.m_d;
}

static uint32_t U32(const std::vector<char>& d, size_t at)
{
	uint32_t v = 0;
	if (at + 4 <= d.size()) memcpy(&v, &d[at], 4);
	return v;
}

// The base game's settings out of the DLL's: ... minor civs | [start points] mode flag | (no table)
static bool Base(const std::vector<char>& own, std::vector<char>* out)
{
	if (own.size() < 60 || U32(own, own.size() - 4) != 0) return false;   // a new game: the table's length is 0
	*out = own;
	out->resize(own.size() - 9);              // the mode (4), the flag (1), the table's length (4)
	out->insert(out->end(), 4, (char)0);      // the advanced start points
	out->insert(out->end(), 4, (char)0xFF);   // the mode: none (-1)
	out->push_back(0);                        // the flag
	return true;
}

// The EXE's handler: a wrapper of its own per call, Read's answer dropped (printed here for the test)
static void Handler(const char* what, const std::vector<char>& d)
{
	const unsigned int id = ((UIntFn)Slot(g_ctx, sCreate))(g_ctx);
	void* info = ((GetFn)Slot(g_ctx, sGet))(g_ctx, id);
	ExeStream s(d);
	printf("exe: %s: Read\n", what);
	const bool ans = ((BoolPtrFn)Slot(info, sRead))(info, &s);
	printf("exe: %s: Read -> %d, %u of %u bytes taken\n", what, (int)ans, s.m_pos, (unsigned)d.size());
	Release(info);
	((VoidUIntFn)Slot(g_ctx, sDestroy))(g_ctx, id);
}

static void GameStarted(bool b)
{
	void* pg = ((PtrFn)Slot(g_ctx, sPreGame))(g_ctx);
	((VoidBoolFn)Slot(pg, sStarted))(pg, b);
	Release(pg);
	printf("exe: setGameStarted(%d)\n", (int)b);
}

static int Run(const std::string& c)
{
	const std::vector<char> own = Own();
	std::vector<char> base;
	if (!Base(own, &base)) return Fail(1, "the DLL's settings are not as expected");
	if (c == "same")
	{
		Handler("the same patch, in the room", own);
		GameStarted(true);
		Handler("the same patch, at the start", own);
		return 0;
	}
	if (c == "room")
	{
		Handler("base-game host", base);
		Handler("base-game host, again at once", base);
		Sleep(5500);
		Handler("base-game host, another room", base);
		Handler("the same patch, a third room", own);
		return 0;
	}
	if (c == "start")
	{
		GameStarted(true);
		Handler("the same patch", own);
		Handler("base-game host, at the start", base);
		return 7;
	}
	return Fail(1, "unknown case");
}

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 4 + 9) return Fail(1, "usage: see the head of join_guard_standin.cpp");
	for (int i = 0; i < 9; ++i)
	{
		g_s[i] = atoi(argv[4 + i]);
		if (g_s[i] < 2 || g_s[i] >= kSlots) return Fail(1, "bad slot");
	}
	SetDllDirectoryA(argv[2]);   // lua51_Win32.dll, which the proxy imports
	const std::string c = argv[3];
	Fill<kSlots - 1>::Do();
	g_vtable[0] = reinterpret_cast<void*>(&QueryInterface);
	g_vtable[1] = reinterpret_cast<void*>(&Destroy);
	g_vtable[g_s[sNetLog]] = reinterpret_cast<void*>(&NetLog);
	g_engine.vtable = g_vtable;
	g_engine.refs = 1;
	HMODULE proxy = LoadLibraryA(argv[1]);
	if (!proxy) return Fail(1, "LoadLibrary failed");
	typedef void* (*GetCtxFn)();
	GetCtxFn get = (GetCtxFn)GetProcAddress(proxy, "DllGetGameContext");
	g_ctx = get ? get() : NULL;
	if (!g_ctx) return Fail(1, "no game context");
	printf("standin: SetDLLIFace -> %d\n", (int)((BoolPtrFn)Slot(g_ctx, sSetIFace))(g_ctx, &g_engine));
	int rc = 1;
	try
	{
		rc = Run(c);
	}
	catch (const std::exception& e)
	{
		return Fail(1, e.what());
	}
	if (rc == 7) return Fail(7, "the call returned where the game must have ended");
	if (rc) return rc;
	((BoolPtrFn)Slot(g_ctx, sSetIFace))(g_ctx, NULL);
	FreeLibrary(proxy);
	printf("standin: done: case %s\n", c.c_str());
	return 0;
}
