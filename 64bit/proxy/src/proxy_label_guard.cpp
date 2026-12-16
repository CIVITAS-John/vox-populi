// proxy_label_guard.cpp - a UI label text of 16 KB or more no longer ends the game (ticket 5467, K72 fix B). See
// proxy_label_guard.h.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Written 2026-12-11 for this repository from the knowledge base's description of the setter (research/06-tooling-and-
// workflows/known-crash-causes.md K72.1); no decompiler output (D83). Toolchain: clang-cl -m32, VC9 headers, C++03.
// x86 only: the guard is entered with the setter's thiscall frame, which __fastcall (ECX, EDX, then the stack, callee
// pops) matches exactly; EDX is passed through untouched.
#include "proxy_label_guard.h"
#include "vp_exe_sigs.h"
#include <stdio.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline test needs only this file)
{
void Log(const char* fmt, ...);
}  // namespace ProxyRtInt

namespace ProxyLabelGuard
{
namespace
{
// The setter's frame: thiscall (control, text), ret 4. Its return value (EAX) is passed back as it is.
typedef uintptr_t(__fastcall* SetterFn)(void* control, void* edx, const char* text);

// ================================================================================================ state
SetterFn volatile g_tramp = NULL;         // the trampoline: the original setter's entry
unsigned char* g_trampMem = NULL;         // its page (VirtualAlloc)
unsigned char* g_site = NULL;             // the setter in the running image
unsigned char g_orig[kSiteBytes] = {0};   // the setter's first bytes as found
unsigned char g_jump[kJumpBytes] = {0};   // what the guard wrote there
bool g_tried = false;
bool g_installed = false;
char g_status[400] = "not installed (no boot yet)";

volatile LONG g_calls = 0;
volatile LONG g_cuts = 0;
volatile LONG g_longest = 0;
volatile LONG g_inside = 0;
volatile LONG g_allocFailed = 0;
volatile LONG g_loudLeft = kLoudCuts;

const char kNewline[] = "[NEWLINE]";
const size_t kNewlineLen = sizeof(kNewline) - 1;

// ================================================================================================ the code write
// Writes n bytes (n <= 8) at `at` in executable memory. When the bytes lie inside one aligned 8-byte word (the setter is
// 16-byte aligned in both known builds), the word is swapped in one locked compare-exchange, so no thread can run a
// half-written instruction. False when the page's protection could not be changed.
bool WriteCode(unsigned char* at, const unsigned char* bytes, int n)
{
	DWORD old = 0;
	if (!VirtualProtect(at, static_cast<SIZE_T>(n), PAGE_EXECUTE_READWRITE, &old)) return false;
	const uintptr_t off = reinterpret_cast<uintptr_t>(at) & 7u;
	if (off + static_cast<uintptr_t>(n) <= 8u)
	{
		volatile LONGLONG* q = reinterpret_cast<volatile LONGLONG*>(reinterpret_cast<uintptr_t>(at) - off);
		for (;;)
		{
			const LONGLONG cur = *q;
			LONGLONG want = cur;
			memcpy(reinterpret_cast<unsigned char*>(&want) + off, bytes, static_cast<size_t>(n));
			if (InterlockedCompareExchange64(q, want, cur) == cur) break;
		}
	}
	else
		memcpy(at, bytes, static_cast<size_t>(n));
	DWORD tmp = 0;
	VirtualProtect(at, static_cast<SIZE_T>(n), old, &tmp);
	FlushInstructionCache(GetCurrentProcess(), at, static_cast<SIZE_T>(n));
	return true;
}

// ================================================================================================ the guard
// Up to 48 characters of the text's start for the cut line, every byte outside printable ASCII as '?'.
void Preview(const char* text, char* out, size_t cap)
{
	size_t k = 0;
	for (; k + 1 < cap && k < 48 && text[k]; ++k)
	{
		const unsigned char c = static_cast<unsigned char>(text[k]);
		out[k] = (c >= 0x20 && c < 0x7F && c != '"') ? static_cast<char>(c) : '?';
	}
	out[k] = 0;
}

// A text of kLimit bytes or more: the cut copy goes to the original setter. Kept out of the common path.
__declspec(noinline) uintptr_t CutAndSet(SetterFn orig, void* control, void* edx, const char* text)
{
	const size_t len = kLimit + strlen(text + kLimit);
	const size_t keep = CutLength(text, len);
	char* buf = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, keep + 1));
	static const char kEmpty[] = "";
	if (buf)
	{
		memcpy(buf, text, keep);
		buf[keep] = 0;
	}
	else
		InterlockedIncrement(&g_allocFailed);
	const LONG n = InterlockedIncrement(&g_cuts);
	for (LONG was = g_longest; static_cast<LONG>(len) > was; was = g_longest)
		if (InterlockedCompareExchange(&g_longest, static_cast<LONG>(len), was) == was) break;
	const LONG loud = InterlockedDecrement(&g_loudLeft);
	if (loud >= 0)
	{
		char start[64];
		Preview(text, start, sizeof(start));
		if (buf)
			ProxyRtInt::Log("label guard: cut %ld: a label text of %lu bytes (\"%s...\") is set as its first %lu bytes (%s); "
			                "the EXE's setter cannot hold 16,384 bytes or more (ticket 5467, K72)%s", static_cast<long>(n),
			                static_cast<unsigned long>(len), start, static_cast<unsigned long>(keep),
			                (keep >= kNewlineFloor && keep + kNewlineLen <= len &&
			                 memcmp(text + keep, kNewline, kNewlineLen) == 0) ? "at a [NEWLINE]" : "at a character boundary",
			                loud == 0 ? "; further cuts are counted only (the unload line)" : "");
		else
			ProxyRtInt::Log("label guard: LOUD: cut %ld: a label text of %lu bytes (\"%s...\"): no memory for the cut copy "
			                "(%lu bytes), so the label is set empty instead (ticket 5467, K72)%s", static_cast<long>(n),
			                static_cast<unsigned long>(len), start, static_cast<unsigned long>(keep + 1),
			                loud == 0 ? "; further cuts are counted only (the unload line)" : "");
	}
	const uintptr_t r = orig(control, edx, buf ? buf : kEmpty);
	if (buf) HeapFree(GetProcessHeap(), 0, buf);
	return r;
}

// The jump's target: the setter's frame (ECX = the control, EDX untouched, the text on the stack, ret 4).
uintptr_t __fastcall GuardedSetText(void* control, void* edx, const char* text)
{
	InterlockedIncrement(&g_inside);
	InterlockedIncrement(&g_calls);
	const SetterFn orig = g_tramp;
	const uintptr_t r = (text && strnlen(text, kLimit) >= kLimit) ? CutAndSet(orig, control, edx, text)
	                                                              : orig(control, edx, text);
	InterlockedDecrement(&g_inside);
	return r;
}

// ================================================================================================ install
const char* Refuse(const char* when, const char* why)
{
	_snprintf_s(g_status, sizeof(g_status), _TRUNCATE, "off (%s): %s", when, why);
	ProxyRtInt::Log("label guard: off (%s): %s; nothing is written, and a UI label text of 16,384 bytes or more still "
	                "ends the game on this EXE (ticket 5467, K72)", when, why);
	return g_status;
}

const char* DoInstall(uintptr_t base, const char* when)
{
	if (g_tried) return g_installed ? NULL : g_status;
	g_tried = true;
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown) return Refuse(when, ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
	if (BuildHasCeg(build))
	{
		_snprintf_s(why, sizeof(why), _TRUNCATE, "%s carries Steam's CEG, which ends the game later for a changed code "
		            "byte, so the guard writes none there", VpExeBuildLabel(build));
		return Refuse(when, why);
	}
	const int syms[] = {VPX_lbg_settext, VPX_lbg_stralloc, VPX_lbg_iat_strnlen, VPX_uid_uimanager};
	for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); ++i)
		if (!ProxyExe::Va(build, syms[i])) return Refuse(when, ProxyExe::NotCarried(why, sizeof(why), "", build, syms[i]));
	static const VpExeSig kSigs[] = {VP_LABELGUARD_PATTERNS(VPEXE_SIG_ENTRY)};
	if (!VpExeCheckSigsOn(build, base, kSigs, static_cast<int>(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))
		return Refuse(when, why);

	unsigned char* site = reinterpret_cast<unsigned char*>(ProxyExe::Addr(build, VPX_lbg_settext, base));
	unsigned char* tramp =
	    static_cast<unsigned char*>(VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (!tramp)
	{
		_snprintf_s(why, sizeof(why), _TRUNCATE, "no memory for the trampoline (error %lu)", GetLastError());
		return Refuse(when, why);
	}
	memcpy(g_orig, site, kSiteBytes);
	memcpy(tramp, site, kSiteBytes);
	tramp[kSiteBytes] = 0xE9;
	const int32_t back = static_cast<int32_t>(reinterpret_cast<uintptr_t>(site + kSiteBytes) -
	                                          reinterpret_cast<uintptr_t>(tramp + kSiteBytes + 5));
	memcpy(tramp + kSiteBytes + 1, &back, 4);
	DWORD old = 0;
	VirtualProtect(tramp, 64, PAGE_EXECUTE_READ, &old);
	FlushInstructionCache(GetCurrentProcess(), tramp, 64);
	g_trampMem = tramp;
	g_tramp = reinterpret_cast<SetterFn>(tramp);

	g_jump[0] = 0xE9;
	const int32_t to = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&GuardedSetText) -
	                                        reinterpret_cast<uintptr_t>(site + kJumpBytes));
	memcpy(g_jump + 1, &to, 4);
	if (!WriteCode(site, g_jump, kJumpBytes) || memcmp(site, g_jump, kJumpBytes) != 0)
	{
		_snprintf_s(why, sizeof(why), _TRUNCATE, "the setter's page could not be written (error %lu)", GetLastError());
		g_tramp = NULL;
		g_trampMem = NULL;
		VirtualFree(tramp, 0, MEM_RELEASE);
		return Refuse(when, why);
	}
	g_site = site;
	g_installed = true;
	_snprintf_s(g_status, sizeof(g_status), _TRUNCATE, "on (%s, %s)", when, VpExeBuildLabel(build));
	ProxyRtInt::Log("label guard: on (%s): %s: the UI label text setter (lbg_settext) jumps to the guard (in memory, "
	                "patterns of the setter and the string allocator matched); a label text of 16,384 bytes or more is "
	                "cut under 16,384 before the EXE copies it (ticket 5467, K72)", when, VpExeBuildLabel(build));
	return NULL;
}

// The setter's bytes back when the site still holds this image's jump; waits (bounded) for calls inside the guard.
// Returns true when the guard had been installed. `how` gets what was done with the site.
bool Unload(const char** how)
{
	*how = "";
	if (!g_installed) return false;
	if (memcmp(g_site, g_jump, kJumpBytes) == 0)
		*how = WriteCode(g_site, g_orig, kJumpBytes) ? "the setter's bytes written back"
		                                            : "LOUD: the setter's page could not be written: the jump stays";
	else
		*how = "LOUD: the setter's first bytes are no longer the guard's jump: left as found";
	for (DWORD waited = 0; g_inside != 0 && waited < kDrainMs; ++waited) Sleep(1);
	// The trampoline is freed only when no call is inside (a call still running may return through it).
	if (g_inside == 0 && g_trampMem) VirtualFree(g_trampMem, 0, MEM_RELEASE);
	g_trampMem = NULL;
	g_installed = false;
	_snprintf_s(g_status, sizeof(g_status), _TRUNCATE, "unloaded (%s)", *how);
	return true;
}
}  // namespace

// ================================================================================================ public
size_t CutLength(const char* text, size_t len)
{
	if (len < kLimit) return len;
	size_t p = kLimit - 1;
	if (p + kNewlineLen > len) p = len - kNewlineLen;
	for (;; --p)
	{
		if (memcmp(text + p, kNewline, kNewlineLen) == 0) return p;
		if (p <= kNewlineFloor) break;
	}
	size_t keep = kLimit - 1;
	for (int back = 0; back < 3 && keep > 0 && (static_cast<unsigned char>(text[keep]) & 0xC0) == 0x80; ++back) --keep;
	return keep;
}

void Install(const char* when)
{
	DoInstall(reinterpret_cast<uintptr_t>(GetModuleHandleW(NULL)), when ? when : "boot");
}

bool OnUnload(char* line, size_t cap)
{
	if (line && cap) line[0] = 0;
	const char* how = "";
	if (!Unload(&how)) return false;
	if (line && cap)
	{
		char counters[500];
		StatusLine(counters, sizeof(counters));
		_snprintf_s(line, cap, _TRUNCATE, "%s (ticket 5467)", counters);
	}
	return true;
}

void StatusLine(char* out, size_t cap)
{
	if (!out || !cap) return;
	_snprintf_s(out, cap, _TRUNCATE, "label guard: %s; calls %ld, cuts %ld (the longest text %ld bytes, no memory for the "
	            "copy %ld), inside now %ld", g_status, static_cast<long>(g_calls), static_cast<long>(g_cuts),
	            static_cast<long>(g_longest), static_cast<long>(g_allocFailed), static_cast<long>(g_inside));
}

namespace Test
{
const char* InstallOn(uintptr_t base)
{
	return DoInstall(base, "test");
}
bool Installed()
{
	return g_installed;
}
const void* Hook()
{
	return reinterpret_cast<const void*>(&GuardedSetText);
}
const void* Trampoline()
{
	return reinterpret_cast<const void*>(g_tramp);
}
long Calls()
{
	return g_calls;
}
long Cuts()
{
	return g_cuts;
}
long Longest()
{
	return g_longest;
}
long Inside()
{
	return g_inside;
}
bool Reset()
{
	const char* how = "";
	const bool was = Unload(&how);
	g_tramp = NULL;
	g_site = NULL;
	g_tried = false;
	g_calls = g_cuts = g_longest = g_inside = g_allocFailed = 0;
	g_loudLeft = kLoudCuts;
	strcpy_s(g_status, sizeof(g_status), "not installed (no boot yet)");
	return was;
}
}  // namespace Test
}  // namespace ProxyLabelGuard
