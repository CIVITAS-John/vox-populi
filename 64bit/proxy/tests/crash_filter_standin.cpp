// crash_filter_standin.cpp - the stand-in that faults, for proxy/tests/test_crash_filter.py (ticket 0419).
// Built with proxy/src/proxy_crash_filter.cpp in the proxy's toolchain (clang-cl -m32, VC9 headers) and, for the unit
// mode, under MSVC /fsanitize=address. With -DCRASH_FILTER_DLL the same file is the small DLL whose exported function
// faults (a fault in a module other than the EXE).
//
//   crash_filter_standin.exe unit
//   crash_filter_standin.exe <fault mode> <work dir>
// Fault modes: the stand-in installs a "previous" filter of its own first (it writes <work>\prev.txt with the code it
// saw and returns EXCEPTION_EXECUTE_HANDLER, so the process ends with the exception's code, as the EXE's own filter
// lets it), then ProxyCrashFilter::Install(<work>\exe-crash.txt, <work>\vpproxy.log), prints the expected place
// ("expect-where: ..."), and faults:
//   av-read av-write av-exec ud2 dll-ud2 div0 cpp stack two nolog badpath uninstalled noprev fastfail planted
//   stack-overlay (ticket 5683: a recursion through overlay\gameoverlayrenderer.dll, a renamed copy of the DLL below,
//   overflows the stack, as a hook recursion with the Steam overlay would)
//   wait (no fault of its own: waits for provoke_fault.py)
// The unit mode also checks the code addresses of a fake stack (ticket 5142, StackUnit; 5683: the foreign lines and
// the overlays line, with overlay\gameoverlayrenderer.dll when it is there); "planted" faults with known values on its
// stack and prints "expect-return:" / "expect-absent:" lines for test_crash_filter.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <stdio.h>
#include <string.h>

#ifdef CRASH_FILTER_DLL
extern "C" __declspec(dllexport) __declspec(naked) void FaultUd2()
{
	__asm { ud2 }
}
// ticket 5683: one step of a recursion that passes through this module (cb calls back into Bounce)
extern "C" __declspec(dllexport) __declspec(noinline) int Bounce(int (*cb)(int), int n)
{
	volatile char pad[64];
	pad[0] = (char)n;
	return cb(n + 1) + pad[0];
}
BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID)
{
	return TRUE;
}
#else
#include "proxy_crash_filter.h"
#include "proxy_addrspace.h"  // ticket 5781: the sample the filter prints under Wine

extern "C" __declspec(noinline) __declspec(naked) void StandinUd2()
{
	__asm { ud2 }
}

static char g_work[MAX_PATH] = "";
static int g_pass = 0, g_fail = 0;

static void Check(const char* name, bool ok, const char* detail = "")
{
	if (ok)
		++g_pass;
	else
		++g_fail;
	printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, (!ok && detail[0]) ? "  [" : "", (!ok && detail[0]) ? detail : "");
	if (!ok && detail[0]) printf("]\n");
}

static LONG WINAPI TestPrev(EXCEPTION_POINTERS* ep)
{
	char p[MAX_PATH + 16], t[64];
	wsprintfA(p, "%s\\prev.txt", g_work);
	wsprintfA(t, "prev saw 0x%08X\r\n", ep && ep->ExceptionRecord ? (unsigned)ep->ExceptionRecord->ExceptionCode : 0u);
	HANDLE f = CreateFileA(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
	if (f != INVALID_HANDLE_VALUE)
	{
		DWORD w;
		WriteFile(f, t, (DWORD)strlen(t), &w, NULL);
		CloseHandle(f);
	}
	return EXCEPTION_EXECUTE_HANDLER;
}

static LONG WINAPI LaterFilter(EXCEPTION_POINTERS*)
{
	return EXCEPTION_CONTINUE_SEARCH;
}

// The preferred ImageBase in this EXE's file (the loader rewrites the mapped header's field under ASLR).
static ULONG_PTR FileImageBase()
{
	char path[MAX_PATH];
	GetModuleFileNameA(NULL, path, MAX_PATH);
	FILE* f = fopen(path, "rb");
	if (!f) return 0;
	static unsigned char b[1024];
	const size_t n = fread(b, 1, sizeof(b), f);
	fclose(f);
	const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)b;
	if (n < sizeof(*dos) || (size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS) > n) return 0;
	return (ULONG_PTR)((const IMAGE_NT_HEADERS*)(b + dos->e_lfanew))->OptionalHeader.ImageBase;
}

static double FakeNow()
{
	return 12.5;
}

static bool Has(const char* hay, const char* needle)
{
	return strstr(hay, needle) != NULL;
}

static int Count(const char* hay, const char* needle)
{
	int n = 0;
	for (const char* p = strstr(hay, needle); p; p = strstr(p + 1, needle)) ++n;
	return n;
}

// "crash_filter_standin.exe+0x<rva> (VA 0x<va>)": how the record writes a code address of this EXE
static void ExeCode(ULONG_PTR v, char* out, ULONG_PTR fileBase)
{
	const ULONG_PTR exe = (ULONG_PTR)GetModuleHandleA(NULL);
	wsprintfA(out, "crash_filter_standin.exe+0x%X (VA 0x%08X)", (unsigned)(v - exe), (unsigned)(fileBase + (v - exe)));
}

static ULONG_PTR FileImageBase();

// ticket 5683: <this EXE's folder>\overlay\gameoverlayrenderer.dll (test_crash_filter.py copies crash_filter_dll.dll
// there): a module with the Steam overlay's file name. NULL when it is not there.
static HMODULE LoadOverlayStandin()
{
	char dll[MAX_PATH + 64];
	GetModuleFileNameA(NULL, dll, MAX_PATH);
	char* slash = strrchr(dll, '\\');
	lstrcpyA(slash ? slash + 1 : dll, "overlay\\gameoverlayrenderer.dll");
	return GetFileAttributesA(dll) == INVALID_FILE_ATTRIBUTES ? NULL : LoadLibraryA(dll);
}

// Ticket 5781: this process counts as running under Wine, with one sample of 41 s ago (invented figures) or none.
static void WineSample(bool sample)
{
	using namespace ProxyAddrSpace;
	SetWine("10.0-test");
	if (!sample) return;
	Sample s;
	ZeroMemory(&s, sizeof(s));
	s.tick = GetTickCount() - 41000;
	s.walk.committed = 2761 * kMb;
	s.walk.priv = 2516 * kMb;
	s.walk.freeBytes = 22 * kMb;
	s.walk.unseen = 1200 * kMb;
	s.walk.unseenRegions = 310;
	s.walk.top = 0xFFFEFFFFu;
	s.walk.longest = 140 * kMb;
	s.virtualSize = 3806 * kMb;
	Count(s);
	Publish(s);
}

// ---------------------------------------------------------------- unit: code addresses from a fake stack (ticket 5142)
// A fake stack in memory of its own (two committed pages, then a reserved one), a fake CONTEXT whose esp and ebp point
// into it, and planted values: code of this EXE, of d3d11.dll (listed by name), of kernel32 (code, not listed), a heap
// pointer, a data address of this EXE, a small number. The record must list exactly the listed code, in slot order.
static void StackUnit()
{
	static char buf[16384];  // 5683: the record's buffer (was 6144)
	char t[256], want[256], k32Text[MAX_PATH + 64];
	const ULONG_PTR fb = FileImageBase();
	char* region = (char*)VirtualAlloc(NULL, 3 * 4096, MEM_RESERVE, PAGE_NOACCESS);
	const bool committed = region && VirtualAlloc(region, 2 * 4096, MEM_COMMIT, PAGE_READWRITE) != NULL;
	Check("stack: the fake stack was allocated", committed);
	if (!committed) return;
	ULONG_PTR* s = (ULONG_PTR*)region;
	memset(s, 0, 2 * 4096);
	HMODULE d3d = LoadLibraryA("d3d11.dll");
	const ULONG_PTR d3dCode = d3d ? (ULONG_PTR)GetProcAddress(d3d, "D3D11CreateDevice") : 0;
	Check("stack: d3d11.dll and D3D11CreateDevice found", d3dCode != 0);
	const ULONG_PTR k32Code = (ULONG_PTR)GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep");
	ProxyCrashFilter::DescribeAddress((const void*)k32Code, k32Text, sizeof(k32Text), NULL, NULL);
	Check("stack: kernel32's Sleep is described as kernel32.dll+0x...", !_strnicmp(k32Text, "kernel32.dll+0x", 15), k32Text);
	void* heap = HeapAlloc(GetProcessHeap(), 0, 64);
	const ULONG_PTR c1 = (ULONG_PTR)&StandinUd2, c2 = (ULONG_PTR)&Count + 3, c3 = (ULONG_PTR)&Check + 1,
	                c4 = (ULONG_PTR)&FakeNow + 2, c5 = (ULONG_PTR)&ExeCode + 4, c6 = (ULONG_PTR)&Has + 5;
	s[0] = 0;
	s[1] = (ULONG_PTR)heap;
	s[2] = c1;
	s[3] = (ULONG_PTR)&g_pass;  // data of this EXE: an image page, not code
	s[4] = k32Code;
	s[5] = d3dCode;
	s[6] = 0x8B3F8D48u;
	s[7] = c2;
	s[10] = (ULONG_PTR)&s[20];  // ebp chain: frame 1 at s[10] (return s[11]), frame 2 at s[20] (return s[21])
	s[11] = c3;
	s[20] = (ULONG_PTR)&s[20];  // the next frame pointer is not above this one: the chain ends
	s[21] = c4;
	s[255] = c5;                // the last slot the scan reads
	s[256] = c6;                // past the scan: not listed
	EXCEPTION_RECORD er;
	memset(&er, 0, sizeof(er));
	er.ExceptionCode = 0xC0000005u;
	er.ExceptionAddress = (PVOID)c1;
	er.NumberParameters = 2;
	er.ExceptionInformation[1] = 0x34;
	CONTEXT ctx;
	memset(&ctx, 0, sizeof(ctx));
	ctx.Esp = (DWORD)(ULONG_PTR)&s[0];
	ctx.Ebp = (DWORD)(ULONG_PTR)&s[10];
	size_t n = ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: the record is complete (the written-by line last)", n == strlen(buf) && Has(buf, "\r\nwritten by: ") &&
	                                                                      n < sizeof(buf) - 1, buf);
	Check("stack: the summary line", Has(buf, "\r\nstack: 256 4-byte slots read upward from the faulting thread's esp; 6 hold "
	                                          "code addresses of the EXE, the proxy, shell_composite.dll or d3d11.dll; 1 hold "
	                                          "code addresses of other modules (named on the foreign lines); no other value is "
	                                          "written\r\n"),
	      buf);
	const char* order[6];
	char lines[6][256];
	const ULONG_PTR slot[6] = {0x8, 0x14, 0x1C, 0x2C, 0x54, 0x3FC};
	const ULONG_PTR val[6] = {c1, d3dCode, c2, c3, c4, c5};
	bool inOrder = true;
	for (int i = 0; i < 6; ++i)
	{
		if (val[i] == d3dCode)
			wsprintfA(t, "d3d11.dll+0x%X", (unsigned)(d3dCode - (ULONG_PTR)d3d));
		else
			ExeCode(val[i], t, fb);
		wsprintfA(lines[i], "\r\nreturn: at esp+0x%X: %s\r\n", (unsigned)slot[i], t);
		order[i] = strstr(buf, lines[i]);
		if (!order[i] || (i && order[i] < order[i - 1])) inOrder = false;
	}
	Check("stack: the six planted code addresses listed as module + offset, in slot order", inOrder, buf);
	Check("stack: six return lines, nothing else listed", Count(buf, "\r\nreturn: ") == 6, buf);
	wsprintfA(want, "0x%08X", (unsigned)(ULONG_PTR)heap);
	Check("stack: the heap pointer is not written", !Has(buf, want), want);
	wsprintfA(want, "0x%08X", (unsigned)(ULONG_PTR)&g_pass);
	Check("stack: the EXE's data address is not written", !Has(buf, want), want);
	ExeCode((ULONG_PTR)&g_pass, t, fb);
	Check("stack: the EXE's data address is not listed as code", !Has(buf, t), t);
	Check("stack: the number 0x8B3F8D48 is not written", !Has(buf, "8B3F8D48"), buf);
	// ticket 5683: code of a module not listed is named on a foreign line (was: not written)
	wsprintfA(want, "\r\nforeign: at esp+0x10: %s\r\n", k32Text);
	Check("stack: kernel32 (code of a module not listed) is named on a foreign line, module + offset", Has(buf, want), buf);
	Check("stack: one foreign line", Count(buf, "\r\nforeign: ") == 1, buf);
	Check("stack: no return line names kernel32", !Has(buf, "\r\nreturn: at esp+0x10:"), buf);
	ExeCode(c6, t, fb);
	Check("stack: a code address past the 256 slots is not listed", !Has(buf, t), t);
	wsprintfA(want, "\r\nframe: 1 at esp+0x2C: %s\r\n", (ExeCode(c3, t, fb), t));
	Check("stack: frame 1 of the ebp chain", Has(buf, want), buf);
	wsprintfA(want, "\r\nframe: 2 at esp+0x54: %s\r\n", (ExeCode(c4, t, fb), t));
	Check("stack: frame 2 of the ebp chain", Has(buf, want), buf);
	Check("stack: the chain ends where the next frame pointer is not above",
	      Has(buf, "\r\nframe: the ebp chain ends after 2 frames: the next frame pointer is not above this one\r\n"), buf);
	{
		const char* keys[] = {"exception ", "code: ", "where: ", "module base: ", "rva: ", "va at the EXE's ImageBase: ",
		                      "access: ", "thread: ", "process: ", "time: ", "flags: ", "stack: ", "return: ", "frame: ",
		                      "address space: ", "address space left: ", "foreign: ", "overlays: ",
		                      "written by: "};
		bool ok = true;
		for (const char* p = buf; *p;)
		{
			bool known = false;
			for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k)
				if (!strncmp(p, keys[k], strlen(keys[k]))) known = true;
			if (!known) ok = false;
			const char* e = strstr(p, "\r\n");
			if (!e) break;
			p = e + 2;
		}
		Check("stack: every line is a known fact", ok, buf);
	}

	// more than 24: the first 24 listed, the count says so
	memset(s, 0, 2 * 4096);
	for (int i = 0; i < 30; ++i) s[i * 2] = c1 + (ULONG_PTR)i;
	ctx.Ebp = 0;
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: 30 code addresses, the first 24 listed", Has(buf, "; 30 hold code addresses of the EXE, the proxy, "
	                                                                "shell_composite.dll or d3d11.dll, the first 24 listed; 0 ") &&
	                                                            Count(buf, "\r\nreturn: ") == 24, buf);
	wsprintfA(want, "\r\nreturn: at esp+0xB8: %s\r\n", (ExeCode(c1 + 23, t, fb), t));
	Check("stack: the 24th is the last listed", Has(buf, want) && !Has(buf, "esp+0xC0:"), buf);
	Check("stack: ebp 0: the chain ends at once",
	      Has(buf, "\r\nframe: the ebp chain ends after 0 frames: the frame pointer is not inside the stack\r\n"), buf);

	// the readable memory ends 4 slots above esp (the third page is only reserved): 4 slots read, no fault
	memset(s, 0, 2 * 4096);
	ULONG_PTR* top = (ULONG_PTR*)(region + 2 * 4096) - 4;
	top[2] = 0;
	top[3] = c2;
	ctx.Esp = (DWORD)(ULONG_PTR)top;
	ctx.Ebp = (DWORD)(ULONG_PTR)&top[2];
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: the scan stops where the readable memory ends",
	      Has(buf, "\r\nstack: 4 4-byte slots read upward from the faulting thread's esp (its readable memory ends there); "
	               "1 hold code addresses"), buf);
	wsprintfA(want, "\r\nreturn: at esp+0xC: %s\r\n", (ExeCode(c2, t, fb), t));
	Check("stack: the last readable slot listed", Has(buf, want), buf);
	wsprintfA(want, "\r\nframe: 1 at esp+0xC: %s\r\n", (ExeCode(c2, t, fb), t));
	Check("stack: a frame in the last two slots is read",
	      Has(buf, want) && Has(buf, "frame: the ebp chain ends after 1 frame: the next frame pointer is not above"), buf);
	ctx.Ebp = (DWORD)(ULONG_PTR)&top[3];  // its return slot would be past the readable end
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: a frame whose return slot is past the end is not read",
	      Has(buf, "\r\nframe: the ebp chain ends after 0 frames: the frame pointer is not inside the stack\r\n"), buf);

	// a frame whose return slot holds no code; a chain longer than the limit
	memset(s, 0, 2 * 4096);
	s[0] = (ULONG_PTR)&s[4];
	s[1] = (ULONG_PTR)heap;
	ctx.Esp = (DWORD)(ULONG_PTR)&s[0];
	ctx.Ebp = (DWORD)(ULONG_PTR)&s[0];
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: a return slot without code ends the chain",
	      Has(buf, "\r\nframe: 1 at esp+0x4: not a code address (not written)\r\n") &&
	          Has(buf, "\r\nframe: the ebp chain ends after 1 frame: its return slot holds no code address\r\n"), buf);
	for (int i = 0; i < 20; ++i)
	{
		s[i * 2] = (ULONG_PTR)&s[i * 2 + 2];
		s[i * 2 + 1] = k32Code;
	}
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	wsprintfA(want, ": a code address of another module: %s\r\n", k32Text);
	Check("stack: frames of other modules are named (module + offset, 5683), and the chain stops at 16",
	      Count(buf, want) == 16 && !Has(buf, "(not listed)\r\n") &&
	          Has(buf, "\r\nframe: the ebp chain ends after 16 frames: the frame limit (16)\r\n") && !Has(buf, "\r\nreturn: "),
	      buf);
	Check("stack: the 20 foreign slots of the chain are named on foreign lines", Count(buf, "\r\nforeign: ") == 20, buf);

	// ticket 5683: more than 96 foreign code addresses: the first 96 named, the count says so
	memset(s, 0, 2 * 4096);
	for (int i = 0; i < 120; ++i) s[i * 2] = k32Code;
	ctx.Ebp = 0;
	n = ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: 120 foreign code addresses, the first 96 named",
	      Has(buf, "; 120 hold code addresses of other modules (named on the foreign lines, the first 96); no other value") &&
	          Count(buf, "\r\nforeign: ") == 96 && n < sizeof(buf) - 1 && Has(buf, "\r\nwritten by: "),
	      buf);
	wsprintfA(want, "\r\nforeign: at esp+0x2F8: %s\r\n", k32Text);
	Check("stack: the 96th is the last named", Has(buf, want) && !Has(buf, "esp+0x300:"), buf);
	{
		// the worst case: every one of the 256 slots a code address (24 listed, 96 foreign), the 16 frames named: fits
		for (int i = 0; i < 256; ++i) s[i] = (i & 1) ? k32Code : c1;
		for (int i = 0; i < 17; ++i) s[i * 8] = (ULONG_PTR)&s[i * 8 + 8];
		ctx.Ebp = (DWORD)(ULONG_PTR)&s[0];
		WineSample(true);  // ticket 5781: with the two longer lines of a record under Wine
		n = ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
		ZeroMemory(&ProxyAddrSpace::State(), sizeof(ProxyAddrSpace::Store));
		Check("stack: the worst case fits the record's 16384 bytes (24 return, 96 foreign, 16 frames)",
		      n < sizeof(buf) - 1 && Count(buf, "\r\nreturn: ") == 24 && Count(buf, "\r\nforeign: ") == 96 &&
		          Has(buf, "\r\nframe: the ebp chain ends after 16 frames") && Has(buf, "\r\nwritten by: "),
		      buf);
		printf("info: worst-case record %u bytes\n", (unsigned)n);
	}
	ctx.Esp = (DWORD)(ULONG_PTR)&s[0];

	// a bad esp: NULL-page, a reserved page, a no-access page
	const char* bad = "\r\nstack: the faulting thread's esp is not in readable memory: no scan and no frame chain\r\n";
	ctx.Esp = 0x10;
	ctx.Ebp = 0x10;
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: esp 0x10: one line, no scan", Has(buf, bad) && !Has(buf, "\r\nreturn: ") && !Has(buf, "\r\nframe: ") &&
	                                                Has(buf, "\r\nwritten by: "), buf);
	ctx.Esp = (DWORD)(ULONG_PTR)(region + 2 * 4096 + 16);
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: esp in reserved memory: one line, no scan", Has(buf, bad) && !Has(buf, "\r\nreturn: "), buf);
	DWORD oldProt = 0;
	VirtualProtect(region, 4096, PAGE_NOACCESS, &oldProt);
	ctx.Esp = (DWORD)(ULONG_PTR)(region + 64);
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: esp in a no-access page: one line, no scan", Has(buf, bad) && !Has(buf, "\r\nreturn: "), buf);
	ctx.Esp = 0xFFFFFFF0u;
	ProxyCrashFilter::FormatRecord(&er, 1, 1, buf, sizeof(buf), &ctx);
	Check("stack: esp at the top of the address space: one line, no scan", Has(buf, bad), buf);
	// a short buffer: cut, terminated, nothing past it, with the stack lines
	char cutbuf[1700];  // 5683: was 1200 with a cap of 1000 (the overlays line moved the return lines past it)
	memset(cutbuf, 'x', sizeof(cutbuf));
	VirtualProtect(region, 4096, PAGE_READWRITE, &oldProt);
	for (int i = 0; i < 30; ++i) s[i] = c1;
	ctx.Esp = (DWORD)(ULONG_PTR)&s[0];
	n = ProxyCrashFilter::FormatRecord(&er, 1, 1, cutbuf, 1500, &ctx);
	Check("stack: cut at cap - 1 inside the return lines", n == 1499 && cutbuf[1499] == 0 && cutbuf[1500] == 'x' &&
	                                                           Has(cutbuf, "\r\nreturn: "), cutbuf);
	HeapFree(GetProcessHeap(), 0, heap);
	VirtualFree(region, 0, MEM_RELEASE);
}

// ------------------------------------------------------------------------------------------------ unit (no fault)
static __declspec(noinline) int Unit()  // 5683: not inlined into main (its buffers kept main's frame past the 256 slots)
{
	char buf[2048], d[512];
	// the code table
	Check("CodeName 0xC0000005", !strcmp(ProxyCrashFilter::CodeName(0xC0000005u), "EXCEPTION_ACCESS_VIOLATION"));
	Check("CodeName 0xC00000FD", !strcmp(ProxyCrashFilter::CodeName(0xC00000FDu), "EXCEPTION_STACK_OVERFLOW"));
	Check("CodeName unknown is empty", ProxyCrashFilter::CodeName(0xC0001234u)[0] == 0);

	// an address in this EXE: module + RVA
	ULONG_PTR base = 0, pref = 0;
	ProxyCrashFilter::DescribeAddress((const void*)&StandinUd2, d, sizeof(d), &base, &pref);
	char want[128];
	wsprintfA(want, "crash_filter_standin.exe+0x%X", (unsigned)((ULONG_PTR)&StandinUd2 - (ULONG_PTR)GetModuleHandleA(NULL)));
	Check("DescribeAddress: an address in the EXE is <exe>+0x<rva>", !_stricmp(d, want), d);
	Check("DescribeAddress: base is the EXE's", base == (ULONG_PTR)GetModuleHandleA(NULL));
	const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)GetModuleHandleA(NULL);
	const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)((const char*)dos + dos->e_lfanew);
	Check("DescribeAddress: the ImageBase is the EXE file's (not the mapped header's)", pref && pref == FileImageBase());
	(void)nt;
	// kernel32
	ProxyCrashFilter::DescribeAddress((const void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep"), d, sizeof(d),
	                                  &base, NULL);
	Check("DescribeAddress: an address in kernel32", !_strnicmp(d, "kernel32.dll+0x", 15), d);
	// no module: the heap, and NULL
	static char heapLike[64];
	void* h = HeapAlloc(GetProcessHeap(), 0, 64);
	ProxyCrashFilter::DescribeAddress(h, d, sizeof(d), &base, &pref);
	Check("DescribeAddress: a heap address is in no module", Has(d, "an address in no module (0x") && base == 0 && pref == 0, d);
	HeapFree(GetProcessHeap(), 0, h);
	ProxyCrashFilter::DescribeAddress(NULL, d, sizeof(d), &base, NULL);
	Check("DescribeAddress: NULL", !strcmp(d, "an address in no module (0x00000000)"), d);
	(void)heapLike;
	// a short buffer is cut, never overrun
	char tiny[8];
	memset(tiny, 'x', sizeof(tiny));
	ProxyCrashFilter::DescribeAddress((const void*)&StandinUd2, tiny, 6, NULL, NULL);
	Check("DescribeAddress: cut at the buffer", strlen(tiny) == 5 && tiny[6] == 'x' && tiny[7] == 'x', tiny);

	// a synthetic access violation in this EXE
	EXCEPTION_RECORD er;
	memset(&er, 0, sizeof(er));
	er.ExceptionCode = 0xC0000005u;
	er.ExceptionAddress = (PVOID)((ULONG_PTR)&StandinUd2);
	er.NumberParameters = 2;
	er.ExceptionInformation[0] = 1;
	er.ExceptionInformation[1] = 0x20;
	size_t n = ProxyCrashFilter::FormatRecord(&er, 1234, 1234, buf, sizeof(buf));
	char first[600];
	wsprintfA(first, "exception 0xC0000005 EXCEPTION_ACCESS_VIOLATION at %s (VA 0x%08X), thread 1234 (the proxy's boot "
	          "thread)\r\n", want, (unsigned)(FileImageBase() + ((ULONG_PTR)&StandinUd2 - (ULONG_PTR)dos)));
	Check("FormatRecord: first line (code, name, module+RVA, VA at the ImageBase, thread)", !strncmp(buf, first, strlen(first)),
	      buf);
	Check("FormatRecord: length returned", n == strlen(buf));
	Check("FormatRecord: access line", Has(buf, "\r\naccess: write to 0x00000020\r\n"), buf);
	Check("FormatRecord: rva line", Has(buf, "\r\nrva: 0x"), buf);
	Check("FormatRecord: thread line on the boot thread", Has(buf, "\r\nthread: 1234 (the proxy's boot thread)\r\n"), buf);
	Check("FormatRecord: the D83 line", Has(buf, "no code bytes and no memory content of the process: of its stack only "
	                                             "addresses inside the code of a module, as module + offset (D83)"), buf);
	// ticket 5683: the overlays line, here with none of the known modules mapped
	Check("FormatRecord: the overlays line (none mapped)",
	      Has(buf, "\r\noverlays: loaded: none; not loaded: gameoverlayrenderer.dll, RTSSHooks.dll, DiscordHook.dll, "
	               "graphics-hook32.dll (by the mapped file's name, ticket 5683)\r\n"), buf);
	Check("FormatRecord: flags continuable", Has(buf, "\r\nflags: 0x0\r\n"), buf);
	// every line is one of the known facts (nothing else can slip in)
	{
		const char* keys[] = {"exception ", "code: ", "where: ", "module base: ", "rva: ", "va at the EXE's ImageBase: ",
		                      "access: ", "thread: ", "process: ", "time: ", "flags: ", "stack: ", "address space: ",
		                      "address space left: ",  // 5781: under Wine only
		                      "overlays: ", "written by: "};  // 5352: address space; 5683: overlays
		bool ok = true;
		for (const char* p = buf; *p;)
		{
			bool known = false;
			for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k)
				if (!strncmp(p, keys[k], strlen(keys[k]))) known = true;
			if (!known) ok = false;
			const char* e = strstr(p, "\r\n");
			if (!e) break;
			p = e + 2;
		}
		Check("FormatRecord: every line is a known fact", ok, buf);
	}
	Check("FormatRecord: no context: one stack line", Has(buf, "\r\nstack: no context record: no scan and no frame chain\r\n"),
	      buf);
	StackUnit();
	// ticket 5683: a module with the Steam overlay's file name is named on the overlays line and on a foreign line
	{
		HMODULE ov = LoadOverlayStandin();
		if (!ov)
			printf("info: overlay stand-in not present (overlay\\gameoverlayrenderer.dll): its checks skipped\n");
		else
		{
			printf("info: overlay stand-in loaded\n");
			static char big[16384];
			ProxyCrashFilter::FormatRecord(&er, 1234, 1234, big, sizeof(big));
			Check("overlays: gameoverlayrenderer.dll mapped: named as loaded",
			      Has(big, "\r\noverlays: loaded: gameoverlayrenderer.dll; not loaded: RTSSHooks.dll, DiscordHook.dll, "
			               "graphics-hook32.dll (by the mapped file's name, ticket 5683)\r\n"), big);
			const ULONG_PTR bounce = (ULONG_PTR)GetProcAddress(ov, "Bounce");
			// a fake stack of its own page (the scan reads 256 slots: never a local array, which ASan guards)
			ULONG_PTR* fake = (ULONG_PTR*)VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
			Check("overlays: the fake stack was allocated", fake != NULL);
			if (!fake) return 1;
			memset(fake, 0, 4096);
			fake[3] = bounce + 7;
			CONTEXT c;
			memset(&c, 0, sizeof(c));
			c.Esp = (DWORD)(ULONG_PTR)&fake[0];
			ProxyCrashFilter::FormatRecord(&er, 1234, 1234, big, sizeof(big), &c);
			char w[128];
			wsprintfA(w, "\r\nforeign: at esp+0xC: gameoverlayrenderer.dll+0x%X\r\n", (unsigned)(bounce + 7 - (ULONG_PTR)ov));
			Check("overlays: a code address in it is named on a foreign line", bounce && Has(big, w), big);
			VirtualFree(fake, 0, MEM_RELEASE);
			FreeLibrary(ov);
			ProxyCrashFilter::FormatRecord(&er, 1234, 1234, big, sizeof(big));
			Check("overlays: unloaded again: none", Has(big, "\r\noverlays: loaded: none; "), big);
		}
	}
	// another thread, an unknown code in no module, noncontinuable, a nested record
	EXCEPTION_RECORD inner;
	memset(&inner, 0, sizeof(inner));
	er.ExceptionCode = 0xC0001234u;
	er.ExceptionAddress = (PVOID)0x30;
	er.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
	er.ExceptionRecord = &inner;
	ProxyCrashFilter::FormatRecord(&er, 77, 1234, buf, sizeof(buf));
	Check("FormatRecord: unknown code, no module",
	      !strncmp(buf, "exception 0xC0001234 at an address in no module (0x00000030), thread 77\r\n", 72), buf);
	Check("FormatRecord: NTSTATUS error name", Has(buf, "\r\ncode: 0xC0001234 NTSTATUS error\r\n"), buf);
	Check("FormatRecord: no access line for another code", !Has(buf, "access:"), buf);
	Check("FormatRecord: thread not the boot thread", Has(buf, "\r\nthread: 77 (not the proxy's boot thread 1234)\r\n"), buf);
	Check("FormatRecord: noncontinuable and nested", Has(buf, "flags: 0x1 (noncontinuable); a nested exception record"), buf);
	// in-page error with its NTSTATUS
	memset(&er, 0, sizeof(er));
	er.ExceptionCode = 0xC0000006u;
	er.ExceptionAddress = (PVOID)0x30;
	er.NumberParameters = 3;
	er.ExceptionInformation[0] = 0;
	er.ExceptionInformation[1] = 0x1000;
	er.ExceptionInformation[2] = 0xC000009Cu;
	ProxyCrashFilter::FormatRecord(&er, 77, 0, buf, sizeof(buf));
	Check("FormatRecord: in-page error with its NTSTATUS", Has(buf, "access: read of 0x00001000 (NTSTATUS 0xC000009C)"), buf);
	Check("FormatRecord: no boot thread known", Has(buf, "\r\nthread: 77\r\n"), buf);
	ProxyCrashFilter::FormatRecord(NULL, 5, 0, buf, sizeof(buf));
	Check("FormatRecord: no record", !strncmp(buf, "exception: no exception record (thread 5)", 41), buf);
	// a short buffer: cut, terminated, nothing past it
	char cutbuf[40];
	memset(cutbuf, 'x', sizeof(cutbuf));
	er.ExceptionCode = 0xC0000005u;
	n = ProxyCrashFilter::FormatRecord(&er, 77, 0, cutbuf, 32);
	Check("FormatRecord: cut at cap - 1", n == 31 && cutbuf[31] == 0 && cutbuf[32] == 'x', cutbuf);

	// Install / Uninstall
	SetUnhandledExceptionFilter(&TestPrev);
	char line[700];
	char path[MAX_PATH];
	wsprintfA(path, "C:\\nowhere-0419\\exe-crash.txt");
	Check("Install: first call", ProxyCrashFilter::Install(path, INVALID_HANDLE_VALUE, GetCurrentThreadId(), &FakeNow, line,
	                                                       sizeof(line)), line);
	Check("Install: the line names the record and the previous filter",
	      Has(line, "exe-crash filter: installed (ticket 0419); record C:\\nowhere-0419\\exe-crash.txt; it hands on to the "
	                "previous filter crash_filter_standin.exe+0x"), line);
	LPTOP_LEVEL_EXCEPTION_FILTER top = SetUnhandledExceptionFilter(&TestPrev);
	SetUnhandledExceptionFilter(top);
	Check("Install: the filter is the process's filter", top == &ProxyCrashFilter::Filter);
	Check("Install: a second call changes nothing", !ProxyCrashFilter::Install("x", NULL, 0, NULL, line, sizeof(line)) &&
	                                                    Has(line, "already installed"), line);
	top = SetUnhandledExceptionFilter(&TestPrev);
	SetUnhandledExceptionFilter(top);
	Check("Install: still ours after the second call (no self-chain)", top == &ProxyCrashFilter::Filter);
	Check("Uninstall: puts the previous filter back", ProxyCrashFilter::Uninstall(line, sizeof(line)) &&
	                                                      Has(line, "removed"), line);
	top = SetUnhandledExceptionFilter(&TestPrev);
	Check("Uninstall: the previous filter is the process's filter", top == &TestPrev);
	Check("Uninstall: a second call does nothing and says nothing", !ProxyCrashFilter::Uninstall(line, sizeof(line)) &&
	                                                                    line[0] == 0, line);
	// installed again (a reload of the proxy has fresh statics; here the same image), then a later filter on top
	Check("Install: again after Uninstall", ProxyCrashFilter::Install("", INVALID_HANDLE_VALUE, 0, NULL, line, sizeof(line)) &&
	                                            Has(line, "record none (no run folder: the log line only)"), line);
	SetUnhandledExceptionFilter(&LaterFilter);
	Check("Uninstall: a later filter on top is left in place (LOUD)",
	      !ProxyCrashFilter::Uninstall(line, sizeof(line)) && Has(line, "LOUD: exe-crash filter: a later filter") &&
	          Has(line, "replaced it; left in place"), line);
	top = SetUnhandledExceptionFilter(NULL);
	Check("Uninstall: the later filter is still the process's filter", top == &LaterFilter);
	// too long a record path
	char longp[MAX_PATH * 3];
	memset(longp, 'a', sizeof(longp) - 1);
	longp[sizeof(longp) - 1] = 0;
	Check("Install: a record path that is too long is refused",
	      !ProxyCrashFilter::Install(longp, NULL, 0, NULL, line, sizeof(line)) && Has(line, "NOT installed"), line);
	Check("Recorded: nothing was recorded in the unit", !ProxyCrashFilter::Recorded());
	printf("crash_filter_unit: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}

// ------------------------------------------------------------------------------------------------ faults
static int Recurse(int n)
{
	volatile char pad[512];
	pad[0] = (char)n;
	if (n == -1) return 0;  // never: keeps -Winfinite-recursion quiet
	return Recurse(n + 1) + pad[0];
}

// ticket 5683: the recursion through the overlay stand-in (EXE -> gameoverlayrenderer.dll's Bounce -> EXE -> ...)
typedef int (*BounceFn)(int (*)(int), int);
static BounceFn g_bounce = NULL;
static int ViaOverlay(int n)
{
	volatile char pad[64];
	pad[0] = (char)n;
	if (n == -1) return 0;  // never: keeps -Winfinite-recursion quiet
	return g_bounce(&ViaOverlay, n) + pad[0];
}

static HANDLE g_go = NULL;
static DWORD WINAPI FaultThread(LPVOID)
{
	WaitForSingleObject(g_go, INFINITE);
	*(volatile int*)0x40 = 1;
	return 0;
}

typedef void (*VoidFn)();

// ticket 5142: a real fault with known values on its stack. Three code addresses of this EXE, a heap pointer, a data
// address and a number sit in a local array above esp when the read of 0x10 faults; the record must list the three, in
// order, 12 and 8 bytes apart, and write none of the others.
static ULONG_PTR* volatile g_sink = NULL;
static __declspec(noinline) void Escape(ULONG_PTR* p)
{
	g_sink = p;  // the array's address escapes: clang keeps it one array (a volatile local array was split into scalars)
}

// ticket 5142: "wait": the main thread sleeps three calls deep until proxy/tests/provoke_fault.py sets its eip
// to 0x10 from outside (the live smoke's tool, tried here first); the record then lists this EXE's code on that stack.
static __declspec(noinline) int WaitDeep(int depth)
{
	if (depth > 0) return WaitDeep(depth - 1) + (int)(g_sink != NULL);
	printf("waiting for an outside fault\n");
	for (int i = 0; i < 600; ++i) Sleep(50);
	printf("standin: FAIL: no outside fault within 30 s\n");
	return 2;
}

static __declspec(noinline) int PlantedFault(ULONG_PTR heap)
{
	ULONG_PTR a[6];
	Escape(a);
	a[0] = (ULONG_PTR)&StandinUd2 + 1;
	a[1] = heap;
	a[2] = (ULONG_PTR)&g_pass;
	a[3] = (ULONG_PTR)&Check + 2;
	a[4] = 0x8B3F8D48u;
	a[5] = (ULONG_PTR)&FakeNow + 3;
	const ULONG_PTR fb = FileImageBase();
	char t[256];
	const int idx[3] = {0, 3, 5};
	for (int i = 0; i < 3; ++i)
	{
		ExeCode(a[idx[i]], t, fb);
		printf("expect-return: %s\n", t);
	}
	printf("expect-absent: 0x%08X\nexpect-absent: 0x%08X\nexpect-absent: 8B3F8D48\n", (unsigned)a[1], (unsigned)a[2]);
	printf("expect-access: read of 0x00000010\n");
	return *(volatile int*)0x10 + (int)a[0];
}

int main(int argc, char** argv)
{
	// ticket 5781: the modes "wine" and "wine-none" are av-read in a process that counts as under Wine
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc >= 2 && !strcmp(argv[1], "unit")) return Unit();
	if (argc < 3)
	{
		printf("usage: crash_filter_standin.exe unit | <mode> <work dir>\n");
		return 2;
	}
	const char* mode = argv[1];
	lstrcpynA(g_work, argv[2], MAX_PATH);
	SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);  // no WER box (noprev, fastfail)
	static char rec[MAX_PATH + 32], logp[MAX_PATH + 32];  // 5683: static, so main's return address is inside the scan
	wsprintfA(rec, !strcmp(mode, "badpath") ? "%s\\no-such-folder\\exe-crash.txt" : "%s\\exe-crash.txt", g_work);
	wsprintfA(logp, "%s\\vpproxy.log", g_work);
	HANDLE log = INVALID_HANDLE_VALUE;
	if (strcmp(mode, "nolog"))
		log = CreateFileA(logp, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
		                  NULL);
	SetUnhandledExceptionFilter(strcmp(mode, "noprev") ? &TestPrev : NULL);
	static char line[700];
	if (!ProxyCrashFilter::Install(rec, log, GetCurrentThreadId(), &FakeNow, line, sizeof(line)))
	{
		printf("standin: FAIL: Install: %s\n", line);
		return 2;
	}
	printf("install: %s\n", line);
	if (!strcmp(mode, "uninstalled"))
	{
		ProxyCrashFilter::Uninstall(line, sizeof(line));
		printf("uninstall: %s\n", line);
	}
	const ULONG_PTR exe = (ULONG_PTR)GetModuleHandleA(NULL);
	if (!strcmp(mode, "wine")) WineSample(true);
	if (!strcmp(mode, "wine-none")) WineSample(false);
	if (!strcmp(mode, "av-read") || !strcmp(mode, "wine") || !strcmp(mode, "wine-none") ||
	    !strcmp(mode, "uninstalled") || !strcmp(mode, "nolog") || !strcmp(mode, "badpath") ||
	    !strcmp(mode, "noprev"))
	{
		printf("expect-access: read of 0x00000010\n");
		return *(volatile int*)0x10;
	}
	if (!strcmp(mode, "planted")) return PlantedFault((ULONG_PTR)HeapAlloc(GetProcessHeap(), 0, 64));
	if (!strcmp(mode, "wait")) return WaitDeep(3);
	if (!strcmp(mode, "av-write"))
	{
		printf("expect-access: write to 0x00000020\n");
		*(volatile int*)0x20 = 1;
		return 0;
	}
	if (!strcmp(mode, "av-exec"))
	{
		VoidFn f = (VoidFn)(ULONG_PTR)0x30;
		f();
		return 0;
	}
	if (!strcmp(mode, "ud2"))
	{
		printf("expect-where: crash_filter_standin.exe+0x%X\n", (unsigned)((ULONG_PTR)&StandinUd2 - exe));
		printf("expect-va: 0x%08X\n", (unsigned)(FileImageBase() + ((ULONG_PTR)&StandinUd2 - exe)));
		StandinUd2();
		return 0;
	}
	if (!strcmp(mode, "dll-ud2"))
	{
		char dll[MAX_PATH];
		GetModuleFileNameA(NULL, dll, MAX_PATH);
		char* slash = strrchr(dll, '\\');
		lstrcpyA(slash ? slash + 1 : dll, "crash_filter_dll.dll");
		HMODULE m = LoadLibraryA(dll);
		VoidFn f = m ? (VoidFn)GetProcAddress(m, "FaultUd2") : NULL;
		if (!f)
		{
			printf("standin: FAIL: crash_filter_dll.dll or FaultUd2 not found\n");
			return 2;
		}
		printf("expect-where: crash_filter_dll.dll+0x%X\n", (unsigned)((ULONG_PTR)f - (ULONG_PTR)m));
		printf("expect-no-va: a DLL's place is module + RVA only\n");
		f();
		return 0;
	}
	if (!strcmp(mode, "div0"))
	{
		volatile int z = 0;
		return 10 / z;
	}
	if (!strcmp(mode, "cpp")) throw 42;
	if (!strcmp(mode, "stack")) return Recurse(0);
	if (!strcmp(mode, "stack-overlay"))
	{
		HMODULE ov = LoadOverlayStandin();
		g_bounce = ov ? (BounceFn)GetProcAddress(ov, "Bounce") : NULL;
		if (!g_bounce)
		{
			printf("standin: FAIL: overlay\\gameoverlayrenderer.dll or its Bounce not found\n");
			return 2;
		}
		printf("expect-foreign: gameoverlayrenderer.dll+0x\n");
		return ViaOverlay(0);
	}
	if (!strcmp(mode, "two"))
	{
		g_go = CreateEventA(NULL, TRUE, FALSE, NULL);
		HANDLE t[2];
		for (int i = 0; i < 2; ++i) t[i] = CreateThread(NULL, 0, &FaultThread, NULL, 0, NULL);
		Sleep(100);
		SetEvent(g_go);
		WaitForMultipleObjects(2, t, TRUE, 10000);
		printf("standin: FAIL: the threads' faults did not end the process\n");
		return 2;
	}
	if (!strcmp(mode, "fastfail"))
	{
		__asm { mov ecx, 7 }  // __fastfail(FAST_FAIL_FATAL_APP_EXIT): int 0x29 (VC9's headers have no __fastfail)
		__asm { int 0x29 }
		return 0;
	}
	printf("standin: FAIL: unknown mode %s\n", mode);
	return 2;
}
#endif
