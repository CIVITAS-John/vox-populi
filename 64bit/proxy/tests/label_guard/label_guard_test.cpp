// label_guard_test.cpp - offline test of proxy/src/proxy_label_guard.cpp (ticket 5467, fork #77, K72 fix B).
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   label_guard_test.exe [--no-fault] [--expect-fail] [-v]
//
// A fake EXE image in this process (VirtualAlloc, executable): a PE header with a known build's stamp and SizeOfImage,
// and the guard's two pattern rows laid at that build's VAs from the build table (vp_exe_sigs.h VpExeLaySigs: the
// template's bytes with the operands rebased and the call into the allocator tied to it). The bytes the templates leave
// free are filled by this program so that the laid setter and allocator RUN: the setter's empty-string operand, its
// strnlen import slot (a stand-in), its copy and update calls (stand-ins), the allocator's ten pool calls (one stand-in
// pool that returns a block { vtable, buffer }). So the guard's jump and trampoline execute the setter's own instruction
// sequence (the build's bytes from the template, nothing of the EXE read at run time) and the allocator's 0 above 16 KB.
// Checks:
//   cut      CutLength alone: 16,383 / 16,384 bytes, a [NEWLINE] at, before and past the window's end, below the floor,
//            UTF-8 characters at the boundary.
//   fail     (fail first, without the guard; left out with --no-fault, the ASan run) 16,383 bytes are set; 16,384 bytes
//            fault inside the setter with fork #77's signature: an access violation reading address 4.
//   install  on build 26577625's layout: installed; the site holds E9 to the guard; the trampoline holds the setter's
//            six first bytes and E9 back to the setter's seventh; the one "on" line; a second install does nothing.
//   jump     through the setter's address: 16,383 bytes unchanged (no cut, no line); 16,384 and 50,600 bytes (fork #77's
//            shape: a title and 560 [NEWLINE] lines) set cut under 16,384 (at a [NEWLINE] for 50,600), one line each, the
//            caller's text unchanged, the old block released, the setter's return value passed back; NULL and "";
//            UTF-8 text cut at a character boundary; more than kLoudCuts cuts: the lines stop, the count goes on.
//   unload   the six bytes back; (without --no-fault) 16,384 bytes fault again; a second unload does nothing.
//   refuse   one log line each and the site unchanged: the CEG build (4390913's layout), an unknown build, a symbol not
//            carried, a byte of the setter's pattern changed, a byte of the allocator's changed, the setter's call into
//            the allocator 4 bytes off (C token).
// Exit code 0 when every check passes, 1 otherwise; --expect-fail inverts one check (the runner's negative test of this
// program's own failure path: exit 1, one FAIL line, the summary one short).
#include "proxy_label_guard.h"
#include "vp_exe_sigs.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace ProxyRtInt
{
std::vector<std::string> g_lines;
void Log(const char* fmt, ...)
{
	char buf[2048];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_lines.push_back(buf);
}
}  // namespace ProxyRtInt

namespace
{
using ProxyLabelGuard::kLimit;
int g_checks = 0, g_passed = 0;
bool g_verbose = false, g_expectFail = false, g_inverted = false;

void Check(bool ok, const char* name, const char* detail = "")
{
	if (g_expectFail && !g_inverted)
	{
		ok = !ok;
		g_inverted = true;
	}
	++g_checks;
	if (ok) ++g_passed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL line:", name, detail[0] ? "  " : "", detail);
}

int LinesWith(const char* needle)
{
	int n = 0;
	for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i)
		if (strstr(ProxyRtInt::g_lines[i].c_str(), needle)) ++n;
	return n;
}
const char* LastLine()
{
	return ProxyRtInt::g_lines.empty() ? "" : ProxyRtInt::g_lines.back().c_str();
}

// ============================================================================================ stand-ins
struct Block;
typedef void(__fastcall* ReleaseFn)(Block* self);
struct Block
{
	void** vtbl;   // slot 1: release (thiscall, no argument)
	char* buf;     // the setter reads it at +4 and copies the text there
	unsigned size;
};
long g_allocs = 0, g_released = 0, g_updates = 0, g_strnlens = 0;

void __fastcall StubRelease(Block* b)
{
	++g_released;
	free(b->buf);
	free(b);
}
void* g_blockVtbl[2] = {NULL, reinterpret_cast<void*>(&StubRelease)};

// A pool's allocation: the allocator calls it with ECX = the size (at most 0x4000 there).
Block* __fastcall StubPool(unsigned size)
{
	++g_allocs;
	Block* b = static_cast<Block*>(malloc(sizeof(Block)));
	b->vtbl = g_blockVtbl;
	b->buf = static_cast<char*>(malloc(size));
	b->size = size;
	return b;
}
size_t __cdecl StubStrnlen(const char* s, size_t n)
{
	++g_strnlens;
	return strnlen(s, n);
}
void* __cdecl StubCopy(void* d, const void* s, size_t n)
{
	return memcpy(d, s, n);
}
const uintptr_t kUpdateResult = 0x54670001u;
uintptr_t __fastcall StubUpdate(void* /*control*/)
{
	++g_updates;
	return kUpdateResult;
}
const char kExeEmpty[] = "";
DWORD g_fakeManager[16];

// ============================================================================================ the fake image
const DWORD kImageAlloc = 0x6600000;   // >= every known build's SizeOfImage
unsigned char* g_base = NULL;
int g_build = 0;
const VpExeSig kSigs[] = {VP_LABELGUARD_PATTERNS(VPEXE_SIG_ENTRY)};
const int kSigCount = static_cast<int>(sizeof(kSigs) / sizeof(kSigs[0]));
unsigned char g_siteOrig[16];

unsigned char* Rt(DWORD va) { return g_base + (va - VPEXE_IMAGE_BASE); }
unsigned char* Site() { return Rt(VpExeVa(g_build, VPX_lbg_settext)); }
void Put32(unsigned char* p, DWORD v) { memcpy(p, &v, 4); }
DWORD Get32(const unsigned char* p)
{
	DWORD v;
	memcpy(&v, p, 4);
	return v;
}
void PutRel(unsigned char* e8, const void* target) { Put32(e8 + 1, (DWORD)(uintptr_t)target - (DWORD)(uintptr_t)(e8 + 5)); }

// The offsets in a row's expanded template where `op` stands with the next four bytes free (a call's rel32, an
// operand the template leaves open).
std::vector<int> FreeOperands(int row, unsigned char op)
{
	std::vector<int> at;
	unsigned char exp[VPEXE_PATTERN_MAX], want[VPEXE_PATTERN_MAX];
	VpExePatternResult r;
	const uint32_t va = VpExeVa(g_build, kSigs[row].sym);
	const int len = VpExeExpandPatternAt(g_build, (uintptr_t)g_base, va, kSigs[row].text, exp, want, VPEXE_PATTERN_MAX, &r);
	for (int k = 0; k + 4 < len; ++k)
		if (exp[k] == op && want[k] && !want[k + 1] && !want[k + 2] && !want[k + 3] && !want[k + 4]) at.push_back(k);
	return at;
}

// Lays the build's layout (broken >= 0: that row's last compared byte flipped) and fills the free bytes with the
// stand-ins. False when a row cannot be laid or the free operands are not where the setter's walk-through puts them.
bool Lay(int build, int broken)
{
	g_build = build;
	if (!VpExeFakeHeader(g_base, build) && build != kVpExeBuildUnknown) return false;
	if (!VpExeLaySigs(build, (uintptr_t)g_base, g_base, kImageAlloc, kSigs, kSigCount, broken)) return false;
	const std::vector<int> calls = FreeOperands(0, 0xE8), movs = FreeOperands(0, 0xBE), pools = FreeOperands(1, 0xE8);
	if (calls.size() != 2 || movs.size() != 1 || pools.size() != 10) return false;
	unsigned char* s = Site();
	Put32(s + movs[0] + 1, (DWORD)(uintptr_t)kExeEmpty);          // mov esi, <the EXE's empty string>
	PutRel(s + calls[0], reinterpret_cast<const void*>(&StubCopy));     // the copy of n + 1 bytes
	PutRel(s + calls[1], reinterpret_cast<const void*>(&StubUpdate));   // the control's update
	unsigned char* a = Rt(VpExeVa(build, VPX_lbg_stralloc));
	for (size_t i = 0; i < pools.size(); ++i) PutRel(a + pools[i], reinterpret_cast<const void*>(&StubPool));
	Put32(Rt(VpExeVa(build, VPX_lbg_iat_strnlen)), (DWORD)(uintptr_t)&StubStrnlen);
	Put32(Rt(VpExeVa(build, VPX_uid_uimanager)), (DWORD)(uintptr_t)g_fakeManager);
	FlushInstructionCache(GetCurrentProcess(), g_base, kImageAlloc);
	memcpy(g_siteOrig, s, sizeof(g_siteOrig));
	return true;
}
bool SiteUnchanged() { return memcmp(Site(), g_siteOrig, sizeof(g_siteOrig)) == 0; }

// ============================================================================================ calling the setter
struct Control
{
	unsigned char head[0xC4];
	Block* block;   // +0xC4: the text's block
	unsigned char tail[0x3C];
};
typedef uintptr_t(__fastcall* SetFn)(void* control, void* edx, const char* text);
SetFn Setter() { return reinterpret_cast<SetFn>(Site()); }

void ClearControl(Control& c)
{
	if (c.block) StubRelease(c.block);
	memset(&c, 0, sizeof(c));
}

// Calls the setter and reports a fault (no stack objects in this frame: a fault leaves no poisoned frame under ASan).
DWORD g_faultCode = 0;
ULONG_PTR g_faultRead = 0, g_faultAddr = 0;
int FilterFault(EXCEPTION_POINTERS* ep)
{
	g_faultCode = ep->ExceptionRecord->ExceptionCode;
	g_faultRead = ep->ExceptionRecord->NumberParameters >= 2 ? ep->ExceptionRecord->ExceptionInformation[0] : 99;
	g_faultAddr = ep->ExceptionRecord->NumberParameters >= 2 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
	return EXCEPTION_EXECUTE_HANDLER;
}
__declspec(noinline) bool CallFaults(Control* c, const char* text)
{
	g_faultCode = 0;
	__try
	{
		Setter()(c, NULL, text);
	}
	__except (FilterFault(GetExceptionInformation()))
	{
		return true;
	}
	return false;
}

std::string Repeat(char ch, size_t n) { return std::string(n, ch); }

// Fork #77's shape: "Gifting a Unit to a City-State:" and 560 lines, 50,600 bytes in all (the last line padded or cut).
std::string Fork77Text()
{
	std::string t = "Gifting a Unit to a City-State:";
	char line[160];
	for (int i = 0; i < 560; ++i)
	{
		_snprintf_s(line, sizeof(line), _TRUNCATE, "[NEWLINE][ICON_BULLET] City-State number %02d of the long list: +30 "
		            "[ICON_CULTURE] Culture", i % 56);
		t += line;
	}
	if (t.size() > 50600) t.resize(50600);
	while (t.size() < 50600) t += '.';
	return t;
}

// ============================================================================================ the cases
void TestCutLength()
{
	using ProxyLabelGuard::CutLength;
	std::string a = Repeat('a', kLimit - 1);
	Check(CutLength(a.c_str(), a.size()) == kLimit - 1, "cut: 16,383 bytes are kept whole");
	a = Repeat('a', kLimit);
	Check(CutLength(a.c_str(), a.size()) == kLimit - 1, "cut: 16,384 bytes without [NEWLINE] keep 16,383");
	std::string b = Repeat('a', 30000);
	b.replace(16380, 9, "[NEWLINE]");
	Check(CutLength(b.c_str(), b.size()) == 16380, "cut: a [NEWLINE] at 16,380: kept up to it");
	b = Repeat('a', 30000);
	b.replace(kLimit - 1, 9, "[NEWLINE]");
	Check(CutLength(b.c_str(), b.size()) == kLimit - 1, "cut: a [NEWLINE] starting at 16,383 is a cut point");
	b = Repeat('a', 30000);
	b.replace(kLimit, 9, "[NEWLINE]");
	b.replace(12000, 9, "[NEWLINE]");
	Check(CutLength(b.c_str(), b.size()) == 12000, "cut: a [NEWLINE] at 16,384 is past the window: the one before it");
	b = Repeat('a', 30000);
	b.replace(100, 9, "[NEWLINE]");
	Check(CutLength(b.c_str(), b.size()) == kLimit - 1, "cut: a [NEWLINE] below the 8 KB floor is no cut point");
	b = Repeat('a', kLimit - 2) + "[NEWLI";
	Check(CutLength(b.c_str(), b.size()) == kLimit - 1, "cut: a [NEWLINE] cut off by the text's end is no cut point");
	std::string u;   // 3-byte characters (U+20AC); 16,383 = 3 x 5,461: the boundary falls on a character's start
	while (u.size() < 20000) u += "\xE2\x82\xAC";
	Check(CutLength(u.c_str(), u.size()) == 16383, "cut: UTF-8 3-byte characters, boundary on a lead byte");
	std::string v = "x";   // shifted by one: the byte at 16,383 is a continuation byte
	while (v.size() < 20000) v += "\xE2\x82\xAC";
	const size_t kv = CutLength(v.c_str(), v.size());
	Check(kv == 16381 && (kv - 1) % 3 == 0, "cut: UTF-8 shifted by one: moved back to the character's lead byte");
}

void TestFailFirst(Control& c)
{
	const std::string ok = Repeat('o', kLimit - 1), bad = Repeat('b', kLimit);
	const uintptr_t r = Setter()(&c, NULL, ok.c_str());
	Check(c.block && c.block->size == kLimit && memcmp(c.block->buf, ok.c_str(), kLimit) == 0 && r == kUpdateResult,
	      "fail first: without the guard 16,383 bytes are set (block of 16,384, the update's return passed back)");
	const bool faulted = CallFaults(&c, bad.c_str());
	char d[160];
	_snprintf_s(d, sizeof(d), _TRUNCATE, "code 0x%08lX read %lu address 0x%lX", g_faultCode, (unsigned long)g_faultRead,
	            (unsigned long)g_faultAddr);
	Check(faulted && g_faultCode == 0xC0000005 && g_faultRead == 0 && g_faultAddr == 4,
	      "fail first: without the guard 16,384 bytes fault in the setter: an access violation reading 0x4 (fork #77)", d);
	c.block = NULL;   // the setter released the old block and stored the allocator's 0 before the fault
}

void TestInstallAndJump(Control& c, bool faults)
{
	ProxyRtInt::g_lines.clear();
	const char* why = ProxyLabelGuard::Test::InstallOn((uintptr_t)g_base);
	Check(why == NULL && ProxyLabelGuard::Test::Installed(), "install: installed on build 26577625's layout", why ? why : "");
	Check(LinesWith("label guard: on (test): Steam build 26577625") == 1 && ProxyRtInt::g_lines.size() == 1,
	      "install: one line, \"on\" with the build", LastLine());
	unsigned char* s = Site();
	const unsigned char* hook = static_cast<const unsigned char*>(ProxyLabelGuard::Test::Hook());
	const unsigned char* tr = static_cast<const unsigned char*>(ProxyLabelGuard::Test::Trampoline());
	Check(s[0] == 0xE9 && (const unsigned char*)(s + 5 + (int32_t)Get32(s + 1)) == hook,
	      "install: the setter's first five bytes are E9 rel32 to the guard");
	Check(s[5] == g_siteOrig[5] && memcmp(s + 6, g_siteOrig + 6, sizeof(g_siteOrig) - 6) == 0,
	      "install: nothing past the five bytes changed");
	Check(tr && memcmp(tr, g_siteOrig, 6) == 0 && tr[6] == 0xE9 &&
	          (const unsigned char*)(tr + 11 + (int32_t)Get32(tr + 7)) == s + 6,
	      "install: the trampoline holds the setter's six first bytes and E9 to the setter's seventh");
	const char* again = ProxyLabelGuard::Test::InstallOn((uintptr_t)g_base);
	Check(again == NULL && ProxyRtInt::g_lines.size() == 1 && s[0] == 0xE9,
	      "install: a second install in one image does nothing (no line, no write)");

	// ---- through the setter's own address (the jump)
	ProxyRtInt::g_lines.clear();
	const long rel0 = g_released;
	const std::string ok = Repeat('o', kLimit - 1);
	uintptr_t r = Setter()(&c, NULL, ok.c_str());
	Check(c.block && c.block->size == kLimit && memcmp(c.block->buf, ok.c_str(), kLimit) == 0 && r == kUpdateResult &&
	          ProxyLabelGuard::Test::Cuts() == 0 && ProxyRtInt::g_lines.empty() && ProxyLabelGuard::Test::Calls() == 1,
	      "jump: 16,383 bytes go through unchanged (no cut, no line), the return value passed back");

	const std::string exact = Repeat('e', kLimit);
	const bool f1 = faults ? CallFaults(&c, exact.c_str()) : (Setter()(&c, NULL, exact.c_str()), false);
	Check(!f1 && c.block && c.block->size == kLimit && strlen(c.block->buf) == kLimit - 1 &&
	          memcmp(c.block->buf, exact.c_str(), kLimit - 1) == 0 && ProxyLabelGuard::Test::Cuts() == 1 &&
	          exact == Repeat('e', kLimit),
	      "jump: 16,384 bytes: no fault, set as its first 16,383 bytes, the caller's text unchanged");
	char want[200];
	_snprintf_s(want, sizeof(want), _TRUNCATE, "a label text of %lu bytes", (unsigned long)kLimit);
	Check(LinesWith("label guard: cut 1: ") == 1 && LinesWith(want) == 1 && LinesWith("is set as its first 16383 bytes") == 1 &&
	          LinesWith("at a character boundary") == 1,
	      "jump: one cut line for 16,384 bytes", LastLine());

	const std::string fork = Fork77Text();
	const std::string forkCopy = fork;
	const bool f2 = faults ? CallFaults(&c, fork.c_str()) : (Setter()(&c, NULL, fork.c_str()), false);
	const size_t k = c.block ? strlen(c.block->buf) : 0;
	char d[200];
	_snprintf_s(d, sizeof(d), _TRUNCATE, "kept %lu", (unsigned long)k);
	Check(!f2 && fork.size() == 50600 && k >= ProxyLabelGuard::kNewlineFloor && k < kLimit &&
	          memcmp(c.block->buf, fork.c_str(), k) == 0 && fork.compare(k, 9, "[NEWLINE]") == 0 && fork == forkCopy &&
	          ProxyLabelGuard::Test::Cuts() == 2 && ProxyLabelGuard::Test::Longest() == 50600,
	      "jump: fork #77's 50,600 bytes: no fault, whole lines kept up to a [NEWLINE] under 16,384, the text unchanged", d);
	Check(LinesWith("label guard: cut 2: a label text of 50600 bytes (\"Gifting a Unit to a City-State:[NEWLINE][ICON_BU...\")") == 1 &&
	          LinesWith("at a [NEWLINE]") == 1,
	      "jump: the cut line names the length, the text's start and the [NEWLINE]", LastLine());
	Check(g_released - rel0 == 2, "jump: each later set released the control's old block (2)");

	std::string u = "x";
	while (u.size() < 20000) u += "\xE2\x82\xAC";
	Setter()(&c, NULL, u.c_str());
	Check(c.block && strlen(c.block->buf) == 16381 && memcmp(c.block->buf, u.c_str(), 16381) == 0,
	      "jump: UTF-8 text: cut at a character boundary");
	r = Setter()(&c, NULL, NULL);
	Check(c.block && c.block->buf[0] == 0 && r == kUpdateResult, "jump: NULL goes on to the setter (the EXE's empty string)");
	r = Setter()(&c, NULL, "");
	Check(c.block && c.block->buf[0] == 0 && r == kUpdateResult, "jump: \"\" goes on to the setter");
	Check(ProxyLabelGuard::Test::Inside() == 0, "jump: no call left inside the guard");

	// ---- more cuts than kLoudCuts: the lines stop, the count goes on
	ProxyRtInt::g_lines.clear();
	const long cuts0 = ProxyLabelGuard::Test::Cuts();
	for (int i = 0; i < 40; ++i) Setter()(&c, NULL, exact.c_str());
	const int lines = LinesWith("label guard: cut ");
	_snprintf_s(d, sizeof(d), _TRUNCATE, "%d lines, cuts %ld", lines, ProxyLabelGuard::Test::Cuts() - cuts0);
	Check(ProxyLabelGuard::Test::Cuts() - cuts0 == 40 && lines == ProxyLabelGuard::kLoudCuts - 3 &&
	          LinesWith("further cuts are counted only") == 1,
	      "jump: 40 more cuts: lines up to kLoudCuts in all (the last says so), every cut counted", d);

	// ---- unload
	char line[600];
	ProxyRtInt::g_lines.clear();
	const bool was = ProxyLabelGuard::OnUnload(line, sizeof(line));
	Check(was && strstr(line, "label guard: unloaded (the setter's bytes written back)") &&
	          strstr(line, "cuts 43 (the longest text 50600 bytes") && ProxyRtInt::g_lines.empty(),
	      "unload: the status line with the counters, nothing logged", line);
	Check(SiteUnchanged(), "unload: the setter's bytes are the original ones again");
	if (faults)
	{
		const bool f3 = CallFaults(&c, exact.c_str());
		Check(f3 && g_faultCode == 0xC0000005 && g_faultAddr == 4, "unload: without the guard 16,384 bytes fault again");
		c.block = NULL;
	}
	Check(!ProxyLabelGuard::OnUnload(line, sizeof(line)) && line[0] == 0, "unload: a second unload does nothing");
	ProxyLabelGuard::Test::Reset();
}

// One refusal: the line, nothing installed, the site as laid.
void Refusal(const char* name, const char* needle)
{
	ProxyRtInt::g_lines.clear();
	const char* why = ProxyLabelGuard::Test::InstallOn((uintptr_t)g_base);
	char d[700];
	_snprintf_s(d, sizeof(d), _TRUNCATE, "%s | %s", why ? why : "(installed)", LastLine());
	Check(why != NULL && !ProxyLabelGuard::Test::Installed() && ProxyRtInt::g_lines.size() == 1 &&
	          strstr(LastLine(), "label guard: off (test): ") && strstr(LastLine(), needle) &&
	          strstr(LastLine(), "nothing is written") && SiteUnchanged(),
	      name, d);
	char line[300];
	Check(!ProxyLabelGuard::OnUnload(line, sizeof(line)), "refuse: unload after a refusal does nothing");
	ProxyLabelGuard::Test::Reset();
}

void TestRefusals()
{
	if (!Lay(kVpExeBuild4390913, -1)) Check(false, "refuse: the 4390913 layout laid");
	Refusal("refuse: the CEG build 4390913: off, nothing written", "carries Steam's CEG");

	if (!Lay(kVpExeBuild26577625, -1)) Check(false, "refuse: the 26577625 layout laid");
	VpExeTestForgetBuild((uintptr_t)g_base);
	Refusal("refuse: an unknown build (the stamp changed)", "not an EXE build the patch knows");

	Lay(kVpExeBuild26577625, -1);
	ProxyExe::Test::DropSymbol(VPX_lbg_settext);
	Refusal("refuse: lbg_settext not carried", "symbol lbg_settext is not carried");
	ProxyExe::Test::DropSymbol(VPX_lbg_iat_strnlen);
	Refusal("refuse: lbg_iat_strnlen not carried", "symbol lbg_iat_strnlen is not carried");
	ProxyExe::Test::DropSymbol(-1);

	Lay(kVpExeBuild26577625, 0);
	Refusal("refuse: a byte of the setter's pattern changed", "pattern 'label text setter' at lbg_settext does not match");
	Lay(kVpExeBuild26577625, 1);
	Refusal("refuse: a byte of the allocator's pattern changed", "pattern 'UI string allocator' at lbg_stralloc does not match");

	Lay(kVpExeBuild26577625, -1);
	const std::vector<int> calls = FreeOperands(0, 0xE8);   // the setter's free calls; the allocator call is the E8 before them
	unsigned char* s = Site();
	unsigned char* e8 = NULL;
	for (int k = calls.empty() ? 0 : calls[0] - 1; k > 0; --k)
		if (s[k] == 0xE8 && s[k - 1] == 0x57)
		{
			e8 = s + k;
			break;
		}
	if (e8) Put32(e8 + 1, Get32(e8 + 1) + 4);
	memcpy(g_siteOrig, s, sizeof(g_siteOrig));
	Check(e8 != NULL, "refuse: the setter's call into the allocator found (push edi; call)");
	Refusal("refuse: the setter's call into the allocator 4 bytes off (C token)", "at lbg_settext does not match");
	Lay(kVpExeBuild26577625, -1);
}
}  // namespace

int main(int argc, char** argv)
{
	bool faults = true;
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		else if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
		else if (!strcmp(argv[i], "--no-fault")) faults = false;
	}
	g_base = static_cast<unsigned char*>(VirtualAlloc(NULL, kImageAlloc, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
	if (!g_base)
	{
		printf("label_guard_test: no memory for the fake image\n");
		return 2;
	}
	TestCutLength();
	Control c;
	memset(&c, 0, sizeof(c));
	const bool laid = Lay(kVpExeBuild26577625, -1);
	Check(laid, "image: build 26577625's layout laid and its free operands filled (2 calls, 1 mov, 10 pool calls)");
	if (laid)
	{
		if (faults) TestFailFirst(c);
		else printf("note: the fault checks are NOT run (--no-fault)\n");
		ClearControl(c);
		TestInstallAndJump(c, faults);
		ClearControl(c);
		TestRefusals();
	}
	ClearControl(c);
	printf("measure: pool allocations %ld, releases %ld, updates %ld, strnlen calls %ld\n", g_allocs, g_released, g_updates,
	       g_strnlens);
	printf("label_guard_test: %d/%d checks passed\n", g_passed, g_checks);
	return g_passed == g_checks ? 0 : 1;
}
