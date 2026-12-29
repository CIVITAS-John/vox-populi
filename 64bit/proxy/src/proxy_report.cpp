// proxy_report.cpp - the local error report of decision D119 (issue 3521): see proxy_report.h. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
// user32, advapi32 and ntdll functions are looked up by name: the proxy's import list does not change.
#include "proxy_report.h"
#include "clean_text.h"  // ticket 6042: the bug report zip's cleaning (header only)
#include "proxy_hags.h"
#include "../../shell/common/vp_overlays.h"  // ticket 0877: RTSS and the known overlays (header only, by path)
#include "../../shell/common/vp_adapters.h"  // ticket 0942: the DXGI adapters and each process's (header only, by path)
#include "../../shell/common/vp_build_origin.h"  // ticket 0953: "DLL build: official | local (...)" (header only, by path)
#include "../../shell/common/vp_release_name.h"  // ticket 5829: the VP64 release in VP64-NOTICE.txt (header only, by path)
#include "../../shell/common/vp_native_machine.h"  // ticket 5365: the native machine (IsWow64Process2; header only, by path)
#include "../../shell/common/vp_data_line.h"  // ticket 5938: the "Vox Populi data:" line (header only, by path)
#include "../../shell/common/vp_commit.h"  // ticket 5662: the commit charge and limit, the page file (header only, by path)
#include "proxy_addrspace.h"  // ticket 5781: the free address space under Wine (header only)
#include "proxy_pack.h"
#include "proxy_session.h"
#include "proxy_u8.h"  // ticket 5212: PackFileState's wide file call
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <exception>   // ticket 6048: std::bad_alloc is caught as std::exception

namespace ProxyReport
{
namespace
{
std::string Fmt(const char* fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	return buf;
}

char LowerA(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
bool AlnumA(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (unsigned char)c >= 0x80;
}

bool MatchAt(const std::string& s, size_t at, const std::string& what)
{
	if (at + what.size() > s.size()) return false;
	for (size_t i = 0; i < what.size(); ++i)
		if (LowerA(s[at + i]) != LowerA(what[i])) return false;
	return true;
}

// Replaces every case-insensitive occurrence of what (bounded: no letter or digit right before or after it when
// bounded is true) by with.
std::string ReplaceAll(const std::string& s, const std::string& what, const std::string& with, bool bounded)
{
	if (what.empty()) return s;
	std::string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size())
	{
		if (MatchAt(s, i, what) &&
		    (!bounded || ((i == 0 || !AlnumA(s[i - 1])) && (i + what.size() == s.size() || !AlnumA(s[i + what.size()])))))
		{
			out += with;
			i += what.size();
		}
		else
			out += s[i++];
	}
	return out;
}

std::string Acp(const std::wstring& w)
{
	if (w.empty()) return std::string();
	const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
	std::string a(n > 0 ? n : 0, '\0');
	if (n > 0) WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &a[0], n, NULL, NULL);
	return a;
}

std::wstring EnvW(const wchar_t* name)
{
	wchar_t buf[1024];
	const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
	return (n > 0 && n < 1024) ? std::wstring(buf, n) : std::wstring();
}

// SteamID64: 17 digits starting 7656119, not part of a longer number.
std::string ScrubSteamIds(const std::string& s)
{
	std::string out;
	size_t i = 0;
	while (i < s.size())
	{
		if (i + 17 <= s.size() && s.compare(i, 7, "7656119") == 0 && (i == 0 || !(s[i - 1] >= '0' && s[i - 1] <= '9')))
		{
			size_t j = i;
			while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
			if (j - i == 17)
			{
				out += "<steamid>";
				i = j;
				continue;
			}
		}
		out += s[i++];
	}
	return out;
}

bool WriteAll(const std::wstring& path, const std::string& bytes, DWORD* err)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		return false;
	}
	DWORD w = 0;
	const BOOL ok = bytes.empty() || WriteFile(h, bytes.data(), (DWORD)bytes.size(), &w, NULL);
	*err = ok ? 0 : GetLastError();
	CloseHandle(h);
	return ok && w == bytes.size();
}

std::string Crlf(const std::string& s)
{
	std::string o;
	o.reserve(s.size() + s.size() / 32);
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) o += '\r';
		o += s[i];
	}
	return o;
}

bool MakeDirsW(const std::wstring& dir, DWORD* err)
{
	if (dir.empty()) return false;
	const DWORD a = GetFileAttributesW(dir.c_str());
	if (a != INVALID_FILE_ATTRIBUTES)
	{
		if (a & FILE_ATTRIBUTE_DIRECTORY) return true;
		*err = ERROR_ALREADY_EXISTS;  // a file in the way
		return false;
	}
	const size_t cut = dir.find_last_of(L"\\/");
	if (cut != std::wstring::npos && cut > 2 && !MakeDirsW(dir.substr(0, cut), err)) return false;
	if (CreateDirectoryW(dir.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS) return true;
	*err = GetLastError();
	return false;
}

std::string BaseName(const std::string& p)
{
	const size_t cut = p.find_last_of("\\/");
	return cut == std::string::npos ? p : p.substr(cut + 1);
}

std::wstring BaseNameW(const std::wstring& p)
{
	const size_t cut = p.find_last_of(L"\\/");
	return cut == std::wstring::npos ? p : p.substr(cut + 1);
}

// The whole file, or its last cap bytes; false when it cannot be read.
bool ReadCappedW(const std::wstring& path, size_t cap, std::string& out, bool* cut, DWORD* err)
{
	*cut = false;
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		return false;
	}
	LARGE_INTEGER sz;
	if (!GetFileSizeEx(h, &sz))
	{
		*err = GetLastError();
		CloseHandle(h);
		return false;
	}
	LONGLONG start = 0;
	if (sz.QuadPart > (LONGLONG)cap)
	{
		start = sz.QuadPart - (LONGLONG)cap;
		*cut = true;
	}
	LARGE_INTEGER at;
	at.QuadPart = start;
	SetFilePointerEx(h, at, NULL, FILE_BEGIN);
	out.resize((size_t)(sz.QuadPart - start));
	DWORD got = 0;
	const BOOL ok = out.empty() || ReadFile(h, &out[0], (DWORD)out.size(), &got, NULL);
	*err = ok ? 0 : GetLastError();
	CloseHandle(h);
	if (!ok) return false;
	out.resize(got);
	if (*cut)
	{
		const size_t nl = out.find('\n');
		if (nl != std::string::npos) out.erase(0, nl + 1);
	}
	return true;
}

std::string Hex32(DWORD v) { return Fmt("0x%08lX", v); }

// Ticket 0858 (upstream issue 13695): the compositor's log of this process, the only file that names the overlay
// target's description (and every tap's install line), which the reports before 0858 left out. The compositor
// (shell/composite/shell_composite.cpp, DllMain) writes VPSHELL_LOG when set, else <out>shell_composite.log, or
// <out>shell_composite.<pid>.log when the rename of an older log was refused (ticket 0385); <out> is VPSHELL_OUT_DIR
// (the proxy sets it, proxy_shell.cpp OutDirFor), else the folder of shell_composite.dll. "" when no compositor is
// loaded in this process and none of these is set (the pack and boot stages before the composite).
std::wstring ShellCompositeLog()
{
	const std::wstring log = EnvW(L"VPSHELL_LOG");
	if (!log.empty()) return log;
	std::wstring dir = EnvW(L"VPSHELL_OUT_DIR");
	if (dir.empty())
	{
		HMODULE m = GetModuleHandleW(L"shell_composite.dll");
		wchar_t p[MAX_PATH];
		const DWORD n = m ? GetModuleFileNameW(m, p, MAX_PATH) : 0;
		if (n == 0 || n >= MAX_PATH) return std::wstring();
		dir.assign(p, n);
		const size_t cut = dir.find_last_of(L"\\/");
		if (cut == std::wstring::npos) return std::wstring();
		dir.erase(cut);
	}
	if (dir[dir.size() - 1] != L'\\' && dir[dir.size() - 1] != L'/') dir += L"\\";
	wchar_t own[40];
	_snwprintf_s(own, 40, _TRUNCATE, L"shell_composite.%lu.log", GetCurrentProcessId());
	if (GetFileAttributesW((dir + own).c_str()) != INVALID_FILE_ATTRIBUTES) return dir + own;
	return dir + L"shell_composite.log";
}
}  // namespace

// ================================================================================================ privacy
std::string Scrub(const std::string& text)
{
	std::string s = text;
	// 1. the profile folder, in UTF-8 and the ANSI code page, with either separator and JSON's doubled backslashes
	std::wstring prof = EnvW(L"USERPROFILE");
	while (!prof.empty() && (prof[prof.size() - 1] == L'\\' || prof[prof.size() - 1] == L'/')) prof.erase(prof.size() - 1);
	if (prof.size() > 3)
	{
		const std::string forms[2] = {ProxySession::Utf8(prof), Acp(prof)};
		for (int f = 0; f < 2; ++f)
		{
			std::string p = forms[f], fwd = p, dbl;
			for (size_t i = 0; i < fwd.size(); ++i)
				if (fwd[i] == '\\') fwd[i] = '/';
			for (size_t i = 0; i < p.size(); ++i)
				dbl += p[i] == '\\' ? std::string("\\\\") : std::string(1, p[i]);
			s = ReplaceAll(s, dbl, "%USERPROFILE%", false);
			s = ReplaceAll(s, p, "%USERPROFILE%", false);
			s = ReplaceAll(s, fwd, "%USERPROFILE%", false);
		}
	}
	// 2. the user and computer names anywhere else, as whole words
	const wchar_t* names[3] = {L"USERNAME", L"COMPUTERNAME", L"USERDOMAIN"};
	const char* subst[3] = {"<user>", "<computer>", "<computer>"};
	for (int k = 0; k < 3; ++k)
	{
		const std::wstring v = EnvW(names[k]);
		if (v.empty()) continue;
		s = ReplaceAll(s, ProxySession::Utf8(v), subst[k], true);
		s = ReplaceAll(s, Acp(v), subst[k], true);
	}
	// 3. SteamID64s; 4. e-mail addresses, IP addresses and short Steam ids, by the bug report zip's own rule (ticket 6042)
	return CleanText::CleanPersonal(ScrubSteamIds(s), false);
}

// ================================================================================================ sections
std::string ExeText()
{
	std::string s;
	wchar_t path[MAX_PATH * 2];
	const DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH * 2);
	const std::wstring exe = n ? std::wstring(path, n) : std::wstring(L"?");
	// Ticket 0588: the build from the one registry (exebuild/include/vp_exe_build.h), stamp and SizeOfImage together.
	const ProxySession::ExeBuild b = ProxySession::ReadExeBuild();
	const VpExeBuildInfo* info = VpExeBuildInfoOf(b.id);
	s += "module: " + ProxySession::Utf8(BaseNameW(exe)) + "\n";
	s += Fmt("build: PE TimeDateStamp 0x%08X, SizeOfImage 0x%08X = %s%s%s\n", b.stamp, b.sizeOfImage,
	         info ? info->label : "not a build the patch knows",
	         info ? (b.devReady ? ", supported only through the DEVELOPER switch VP64_DEV_READY_BUILD"
	                 : b.supported ? ", supported by this binary"
	                               : ", NOT supported by this version of the patch yet")
	              : "",
	         b.test ? " (VPPROXY_TEST_EXE_BUILD, a test switch)" : "");
	WIN32_FILE_ATTRIBUTE_DATA fa;
	if (GetFileAttributesExW(exe.c_str(), GetFileExInfoStandard, &fa))
		s += Fmt("file size: %I64u bytes\n", ((unsigned __int64)fa.nFileSizeHigh << 32) | fa.nFileSizeLow);
	return s;
}

std::string SystemText()
{
	std::string s;
	// Windows version (RtlGetVersion: GetVersionEx lies to programs without a manifest entry)
	typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOEXW*);
	HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	RtlGetVersionFn rgv = nt ? (RtlGetVersionFn)GetProcAddress(nt, "RtlGetVersion") : NULL;
	OSVERSIONINFOEXW vi;
	memset(&vi, 0, sizeof(vi));
	vi.dwOSVersionInfoSize = sizeof(vi);
	if (rgv && rgv(&vi) == 0)
		s += Fmt("windows: %lu.%lu build %lu, service pack %u.%u, product type %u\n", vi.dwMajorVersion, vi.dwMinorVersion,
		         vi.dwBuildNumber, vi.wServicePackMajor, vi.wServicePackMinor, vi.wProductType);
	else
		s += "windows: RtlGetVersion not available\n";
	BOOL wow = FALSE;
	IsWow64Process(GetCurrentProcess(), &wow);
	SYSTEM_INFO si;
	GetNativeSystemInfo(&si);
	// ticket 5365: in the 32-bit EXE GetNativeSystemInfo reads the emulated architecture on ARM64; the native machine
	s += Fmt("processors: %lu (%s), this process %s\n", si.dwNumberOfProcessors,
	         VpNativeMachine::ArchText(si.wProcessorArchitecture).c_str(),
	         wow ? "32-bit on a 64-bit Windows (WOW64)" : "native");
	// memory
	MEMORYSTATUSEX ms;
	ms.dwLength = sizeof(ms);
	if (GlobalMemoryStatusEx(&ms))
	{
		s += Fmt("memory: physical %I64u MB, available %I64u MB; this process's virtual %I64u MB, available %I64u MB\n",
		         ms.ullTotalPhys >> 20, ms.ullAvailPhys >> 20, ms.ullTotalVirtual >> 20, ms.ullAvailVirtual >> 20);
		s += VpCommit::Line(ms);  // ticket 5662: the system's commit charge and limit, the page file setting (K80)
	}
	{
		// the largest free block of this process's address space (the 32-bit EXE's limit, bug 0102)
		SIZE_T largest = 0;
		MEMORY_BASIC_INFORMATION mi;
		for (const char* p = (const char*)0x10000; VirtualQuery(p, &mi, sizeof(mi)) == sizeof(mi);)
		{
			if (mi.State == MEM_FREE && mi.RegionSize > largest) largest = mi.RegionSize;
			const char* next = (const char*)mi.BaseAddress + mi.RegionSize;
			if (next <= p) break;
			p = next;
		}
		s += Fmt("address space: largest free block %lu MB", (unsigned long)(largest >> 20));
		// ticket 5781: under Wine VirtualQuery's free figures can be wrong; the sampler's newest sample beside them
		char note[900];
		ProxyAddrSpace::Text t(note, sizeof(note));
		ProxyAddrSpace::AppendWineNote(t);
		if (ProxyAddrSpace::UnderWine())
		{
			t.s("\naddress space left: ");
			ProxyAddrSpace::AppendSample(t, ProxyAddrSpace::Newest(), GetTickCount());
		}
		s += note;
		s += "\n";
	}
	typedef struct
	{
		DWORD cb, PageFaultCount;
		SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage,
		    QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage, PrivateUsage;
	} PMC;
	typedef BOOL(WINAPI * GetPmiFn)(HANDLE, PMC*, DWORD);
	GetPmiFn gpmi = (GetPmiFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
	PMC pmc;
	memset(&pmc, 0, sizeof(pmc));
	pmc.cb = sizeof(pmc);
	if (gpmi && gpmi(GetCurrentProcess(), &pmc, sizeof(pmc)))
		s += Fmt("this process: private %lu MB, working set %lu MB (peak %lu MB)\n", (unsigned long)(pmc.PrivateUsage >> 20),
		         (unsigned long)(pmc.WorkingSetSize >> 20), (unsigned long)(pmc.PeakWorkingSetSize >> 20));
	// GPU, driver, display mode (user32 and advapi32 by name)
	HMODULE u = LoadLibraryW(L"user32.dll");
	HMODULE adv = LoadLibraryW(L"advapi32.dll");
	typedef BOOL(WINAPI * EnumDdFn)(LPCSTR, DWORD, PDISPLAY_DEVICEA, DWORD);
	typedef BOOL(WINAPI * EnumDsFn)(LPCSTR, DWORD, DEVMODEA*);
	typedef LONG(WINAPI * RegOpenFn)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
	typedef LONG(WINAPI * RegQueryFn)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
	typedef LONG(WINAPI * RegCloseFn)(HKEY);
	EnumDdFn enumDd = u ? (EnumDdFn)GetProcAddress(u, "EnumDisplayDevicesA") : NULL;
	EnumDsFn enumDs = u ? (EnumDsFn)GetProcAddress(u, "EnumDisplaySettingsA") : NULL;
	RegOpenFn regOpen = adv ? (RegOpenFn)GetProcAddress(adv, "RegOpenKeyExA") : NULL;
	RegQueryFn regQuery = adv ? (RegQueryFn)GetProcAddress(adv, "RegQueryValueExA") : NULL;
	RegCloseFn regClose = adv ? (RegCloseFn)GetProcAddress(adv, "RegCloseKey") : NULL;
	if (enumDd)
	{
		std::string seen;
		for (DWORD i = 0; i < 16; ++i)
		{
			DISPLAY_DEVICEA dd;
			memset(&dd, 0, sizeof(dd));
			dd.cb = sizeof(dd);
			if (!enumDd(NULL, i, &dd, 0)) break;
			const bool primary = (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
			const bool attached = (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0;
			if (!attached && !primary) continue;
			std::string drv = "driver version not readable";
			// DeviceKey: \Registry\Machine\System\CurrentControlSet\Control\Video\{GUID}\0000
			const char* key = strstr(dd.DeviceKey, "\\System\\");
			if (!key) key = strstr(dd.DeviceKey, "\\SYSTEM\\");
			if (key && regOpen && regQuery && regClose)
			{
				HKEY hk;
				if (regOpen(HKEY_LOCAL_MACHINE, key + 1, 0, KEY_READ, &hk) == 0)
				{
					char ver[128] = "", date[128] = "";
					DWORD t = 0, n1 = sizeof(ver) - 1, n2 = sizeof(date) - 1;
					regQuery(hk, "DriverVersion", NULL, &t, (LPBYTE)ver, &n1);
					regQuery(hk, "DriverDate", NULL, &t, (LPBYTE)date, &n2);
					regClose(hk);
					if (ver[0]) drv = Fmt("driver %s (%s)", ver, date[0] ? date : "no date");
				}
			}
			std::string mode = "mode not readable";
			DEVMODEA dm;
			memset(&dm, 0, sizeof(dm));
			dm.dmSize = sizeof(dm);
			if (enumDs && enumDs(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
				mode = Fmt("%lux%lu, %lu bpp, %lu Hz", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel,
				           dm.dmDisplayFrequency);
			s += Fmt("display %lu%s: %s; %s; %s\n", i, primary ? " (primary)" : "", dd.DeviceString, drv.c_str(),
			         mode.c_str());
		}
	}
	else
		s += "display: user32 not available\n";
	// ticket 0869: Hardware-accelerated GPU scheduling as set (read only; the frame hand-over's GPU fence depends on it)
	s += ProxyHags::Line(regOpen, regQuery, regClose);
	// ticket 0877 (fork issue #14): the known hook modules in the EXE's process and the overlay programs running
	s += VpOverlays::ModulesLine("the EXE");
	s += VpOverlays::ProgramsLine();
	s += RingSyncLine();  // ticket 0875
	return s;
}

// Ticket 0942 (fork issue #14's hybrid-graphics case): the DXGI adapters, the adapter the EXE's composite device is on
// (this process's shell_composite.log) and the server's (the run folder's server.log), and whether they differ. The last
// lines of [system], after SystemText (which has no run folder).
static std::string AdapterText(const std::string& runDir)
{
	return VpAdapters::Lines(ShellCompositeLog(),
	                         runDir.empty() ? std::wstring() : ProxySession::Widen(runDir) + L"\\server.log",
	                         "no compositor in this process", "no run folder, so no server.log");
}

// Ticket 0875 (epic 0686 F1): the frame hand-over's sync in force and, when it fell back to CPU sync, the failing step and
// its HRESULT, from the compositor of this process (shell_composite.cpp VPShell_RingSync; the same module name as
// ShellCompositeLog). One line always.
std::string RingSyncLine()
{
	typedef int(__cdecl * RingSyncFn)(char*, unsigned);
	HMODULE m = GetModuleHandleW(L"shell_composite.dll");
	RingSyncFn fn = m ? (RingSyncFn)GetProcAddress(m, "VPShell_RingSync") : NULL;
	if (!m) return "frame hand-over: no compositor in this process\n";
	// a compositor before ticket 0875
	if (!fn) return "frame hand-over: the compositor has no VPShell_RingSync (an older compositor)\n";
	char b[512] = "";
	fn(b, (unsigned)sizeof(b));
	b[sizeof(b) - 1] = 0;
	return std::string("frame hand-over: ") + b + "\n";
}

std::string Tail(const std::string& path, size_t n, std::string* why)
{
	std::string out;
	bool cut = false;
	DWORD err = 0;
	if (!ReadCappedW(ProxySession::Widen(path), n, out, &cut, &err))
	{
		if (why) *why = Fmt("cannot be read (error %lu)", err);
		return std::string();
	}
	return out;
}

// ================================================================================================ ticket 0930
namespace
{
const DWORD kCopyBuf = 256 * 1024;  // the copy's buffer (heap; the EXE's address space may be tight at its end)

bool ReadAt(HANDLE h, ULONGLONG at, char* buf, DWORD n, DWORD* got, DWORD* err)
{
	LARGE_INTEGER p;
	p.QuadPart = (LONGLONG)at;
	if (!SetFilePointerEx(h, p, NULL, FILE_BEGIN) || !ReadFile(h, buf, n, got, NULL))
	{
		*err = GetLastError();
		return false;
	}
	return true;
}

bool WriteBytes(HANDLE h, const char* p, DWORD n, DWORD* err)
{
	DWORD w = 0;
	if (n && (!WriteFile(h, p, n, &w, NULL) || w != n))
	{
		*err = GetLastError();
		if (!*err) *err = ERROR_WRITE_FAULT;
		return false;
	}
	return true;
}

// [from, to) of in appended to out; false (with *err) at a read or write error. A source shorter than to (it cannot
// shrink while the composite appends; a test may cut it) ends the copy early without an error.
bool CopyRange(HANDLE in, HANDLE out, ULONGLONG from, ULONGLONG to, char* buf, ULONGLONG* copied, DWORD* err)
{
	while (from < to)
	{
		const DWORD want = (DWORD)(to - from < kCopyBuf ? to - from : kCopyBuf);
		DWORD got = 0;
		if (!ReadAt(in, from, buf, want, &got, err)) return false;
		if (got == 0) return true;
		if (!WriteBytes(out, buf, got, err)) return false;
		from += got;
		*copied += got;
	}
	return true;
}

// The end of the last whole line at or before at (after its '\n'), looked for in the kCopyBuf bytes before at; at
// itself when that window holds no line end. lastNl false: the start of the first whole line at or after at (after the
// first '\n' in the window from at); at when none.
ULONGLONG LineBound(HANDLE in, ULONGLONG at, ULONGLONG lo, ULONGLONG hi, bool lastNl, char* buf)
{
	DWORD err = 0, got = 0;
	if (lastNl)
	{
		const ULONGLONG from = at - lo > kCopyBuf ? at - kCopyBuf : lo;
		if (!ReadAt(in, from, buf, (DWORD)(at - from), &got, &err)) return at;
		for (DWORD i = got; i > 0; --i)
			if (buf[i - 1] == '\n') return from + i;
		return at;
	}
	const DWORD n = (DWORD)(hi - at > kCopyBuf ? kCopyBuf : hi - at);
	if (!ReadAt(in, at, buf, n, &got, &err)) return at;
	for (DWORD i = 0; i < got; ++i)
		if (buf[i] == '\n') return at + i + 1;
	return at;
}
}  // namespace

bool CopyCompositeLog(const std::wstring& runDir, const char* when, std::string* line, size_t cap)
{
	const char* w = when && *when ? when : "the end";
	if (runDir.empty())
	{
		*line = Fmt("composite log: not copied at %s: no run folder", w);
		return false;
	}
	const std::wstring src = ShellCompositeLog();
	if (src.empty())
	{
		*line = Fmt("composite log: not copied at %s: no compositor log in this process", w);
		return false;
	}
	const std::string srcShown = ProxySession::Utf8(src);
	std::wstring dst = runDir;
	if (dst[dst.size() - 1] != L'\\' && dst[dst.size() - 1] != L'/') dst += L"\\";
	dst += L"shell_composite.log";
	{
		wchar_t a[MAX_PATH * 2], b[MAX_PATH * 2];
		const DWORD na = GetFullPathNameW(src.c_str(), MAX_PATH * 2, a, NULL);
		const DWORD nb = GetFullPathNameW(dst.c_str(), MAX_PATH * 2, b, NULL);
		if (na && na < MAX_PATH * 2 && nb && nb < MAX_PATH * 2 && _wcsicmp(a, b) == 0)
		{
			*line = Fmt("composite log: not copied at %s: %s is the run folder's own file", w, srcShown.c_str());
			return false;
		}
	}
	const DWORD t0 = GetTickCount();
	// the composite holds its log open for appending with share read and write (_SH_DENYNO): a reader must allow both
	HANDLE in = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (in == INVALID_HANDLE_VALUE)
	{
		const DWORD e = GetLastError();
		*line = Fmt("composite log: not copied at %s: %s cannot be read (error %lu)", w, srcShown.c_str(), e);
		return false;
	}
	LARGE_INTEGER sz;
	if (!GetFileSizeEx(in, &sz))
	{
		const DWORD e = GetLastError();
		CloseHandle(in);
		*line = Fmt("composite log: not copied at %s: the size of %s cannot be read (error %lu)", w, srcShown.c_str(), e);
		return false;
	}
	char* buf = (char*)VirtualAlloc(NULL, kCopyBuf, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!buf)
	{
		const DWORD e = GetLastError();
		CloseHandle(in);
		*line = Fmt("composite log: not copied at %s: no %lu KB buffer (error %lu)", w, (unsigned long)(kCopyBuf / 1024), e);
		return false;
	}
	HANDLE out = CreateFileW(dst.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (out == INVALID_HANDLE_VALUE)
	{
		const DWORD e = GetLastError();
		VirtualFree(buf, 0, MEM_RELEASE);
		CloseHandle(in);
		*line = Fmt("composite log: not copied at %s: %s cannot be written (error %lu)", w, ProxySession::Utf8(dst).c_str(), e);
		return false;
	}
	const ULONGLONG size = (ULONGLONG)sz.QuadPart, capB = cap < 1024 ? 1024 : (ULONGLONG)cap;
	ULONGLONG copied = 0, leftOut = 0;
	DWORD err = 0;
	bool ok;
	if (size <= capB)
		ok = CopyRange(in, out, 0, size, buf, &copied, &err);
	else
	{
		// its head (the boot's and the taps' install lines) and its tail (the last frames and the end), whole lines
		const ULONGLONG headB = capB / 8, tailB = capB - headB;
		const ULONGLONG headEnd = LineBound(in, headB, 0, size, true, buf);
		const ULONGLONG tailStart = LineBound(in, size - tailB, headEnd, size, false, buf);
		leftOut = tailStart - headEnd;
		ok = CopyRange(in, out, 0, headEnd, buf, &copied, &err);
		if (ok)
		{
			const std::string mark = Fmt("\r\n(... %I64u bytes of the log left out here by the copy: it keeps the first %I64u "
			                             "and the last %I64u bytes; the whole log is %s ...)\r\n",
			                             leftOut, headEnd, size - tailStart, srcShown.c_str());
			ok = WriteBytes(out, mark.data(), (DWORD)mark.size(), &err);
		}
		if (ok) ok = CopyRange(in, out, tailStart, size, buf, &copied, &err);
	}
	VirtualFree(buf, 0, MEM_RELEASE);
	CloseHandle(in);
	if (!FlushFileBuffers(out) && ok)
	{
		err = GetLastError();
		ok = false;
	}
	CloseHandle(out);
	const DWORD ms = GetTickCount() - t0;
	if (!ok)
	{
		DeleteFileW(dst.c_str());  // never a half copy that reads as the whole log
		*line = Fmt("composite log: not copied at %s: %s into the run folder failed after %I64u bytes (error %lu)", w,
		            srcShown.c_str(), copied, err);
		return false;
	}
	if (leftOut)
		*line = Fmt("composite log: %s copied into the run folder at %s: %I64u of its %I64u bytes in %lu ms (cut: its head "
		            "and tail kept, %I64u bytes left out)", srcShown.c_str(), w, copied, size, (unsigned long)ms, leftOut);
	else
		*line = Fmt("composite log: %s copied into the run folder at %s: %I64u bytes in %lu ms", srcShown.c_str(), w, copied,
		            (unsigned long)ms);
	return true;
}

namespace
{
bool WordCharA(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

// word as a whole word of [line, end): no letter or digit right before or after it (an underscore separates)
bool HasWord(const std::string& s, size_t line, size_t end, const char* word)
{
	const size_t n = strlen(word);
	for (size_t at = s.find(word, line); at != std::string::npos && at + n <= end; at = s.find(word, at + 1))
		if ((at == line || !WordCharA(s[at - 1])) && (at + n == end || !WordCharA(s[at + n]))) return true;
	return false;
}
}  // namespace

std::string LastFailureLine(const std::string& text, size_t maxLen)
{
	size_t end = text.size();
	while (end > 0)
	{
		const size_t nl = text.rfind('\n', end - 1);
		const size_t start = nl == std::string::npos ? 0 : nl + 1;
		if (start < end && (HasWord(text, start, end, "FAILED") || HasWord(text, start, end, "LOUD")))
		{
			std::string line = text.substr(start, end - start);
			for (size_t i = 0; i < line.size(); ++i)
				if ((unsigned char)line[i] < 0x20 || line[i] == 0x7F) line[i] = ' ';
			while (!line.empty() && line[line.size() - 1] == ' ') line.erase(line.size() - 1);
			if (line.size() > maxLen)
			{
				size_t cut = maxLen;
				while (cut > 0 && ((unsigned char)line[cut] & 0xC0) == 0x80) --cut;  // not inside a UTF-8 sequence
				line = line.substr(0, cut) + " [...]";
			}
			return line;
		}
		if (nl == std::string::npos) break;
		end = nl;
	}
	return std::string();
}

std::string ServerReason(const std::string& text, size_t maxLen)
{
	static const char kVerdict[] = "result: ";
	static const char kFailed[] = "FAILED: ";
	static const char kTail[] = "; remote mode, section ";
	const size_t nv = sizeof(kVerdict) - 1, nf = sizeof(kFailed) - 1;
	size_t end = text.size();
	while (end > 0)
	{
		const size_t nl = text.rfind('\n', end - 1);
		const size_t start = nl == std::string::npos ? 0 : nl + 1;
		std::string line = text.substr(start, end - start);
		if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
		size_t at = std::string::npos;  // where "result: " begins: the line's start, or right after its "[ time] " stamp
		if (line.compare(0, nv, kVerdict) == 0)
			at = 0;
		else if (!line.empty() && line[0] == '[')
		{
			const size_t close = line.find(']');
			if (close != std::string::npos && line.compare(close + 1, 1 + nv, std::string(" ") + kVerdict) == 0) at = close + 2;
		}
		if (at != std::string::npos)
		{
			// the last verdict decides: a later "result: passed" (or a FAILED without a reason) means no reason
			if (line.compare(at + nv, nf, kFailed) != 0) return std::string();
			std::string why = line.substr(at + nv + nf);
			const size_t tail = why.rfind(kTail);
			if (tail != std::string::npos) why.erase(tail);
			for (size_t i = 0; i < why.size(); ++i)
				if ((unsigned char)why[i] < 0x20 || why[i] == 0x7F) why[i] = ' ';
			while (!why.empty() && why[why.size() - 1] == ' ') why.erase(why.size() - 1);
			while (!why.empty() && why[0] == ' ') why.erase(0, 1);
			if (why.size() > maxLen)
			{
				size_t cut = maxLen;
				while (cut > 0 && ((unsigned char)why[cut] & 0xC0) == 0x80) --cut;  // not inside a UTF-8 sequence
				why = why.substr(0, cut) + " [...]";
			}
			return why;
		}
		if (nl == std::string::npos) break;
		end = nl;
	}
	return std::string();
}

// ================================================================================================ ticket 5212
PackFile PackFileState(const std::string& path, const std::string& expected, std::string* got)
{
	if (got) got->clear();
	const DWORD at = U8::Attributes(path);
	if (at == INVALID_FILE_ATTRIBUTES)
	{
		const DWORD e = GetLastError();
		return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? kPackFileGone : kPackFileUnknown;
	}
	if (at & FILE_ATTRIBUTE_DIRECTORY) return kPackFileChanged;  // a folder where the file belongs
	if (expected.empty()) return kPackFileUnknown;
	std::string hex, why;
	if (!ProxyPack::Sha256File(path, hex, why, NULL)) return kPackFileUnknown;
	if (got) *got = hex;
	return hex == expected ? kPackFileOk : kPackFileChanged;
}

const char* PackFileName(PackFile st)
{
	switch (st)
	{
	case kPackFileOk: return "ok";
	case kPackFileGone: return "gone";
	case kPackFileChanged: return "changed";
	case kPackFileBlocked: return "blocked";
	default: return "unknown";
	}
}

std::string ShownName(const std::string& path)
{
	const size_t f = path.find_last_of("\\/");
	if (f == std::string::npos) return path;
	const size_t d = f == 0 ? std::string::npos : path.find_last_of("\\/", f - 1);
	const std::string folder = path.substr(d == std::string::npos ? 0 : d + 1, f - (d == std::string::npos ? 0 : d + 1));
	return folder.empty() || folder.find(':') != std::string::npos ? path.substr(f + 1)
	                                                                : folder + "\\" + path.substr(f + 1);
}

std::string PackFileAdvice(const std::string& shown, PackFile st)
{
	static const char kWhere[] = "Windows Security > Virus & threat protection > Protection history (or your antivirus "
	                             "program's quarantine)";
	switch (st)
	{
	case kPackFileGone:
		return shown + " is missing. Antivirus programs sometimes remove it: check " + kWhere +
		       ", restore the file and allow it, or run the VP64 patch installer again.";
	case kPackFileChanged:
		return shown + " is not the file the VP64 patch installer put there. Run the installer again; if an antivirus "
		       "program changed or replaced the file, check " + kWhere + " and allow it.";
	case kPackFileBlocked:
		return "Windows or an antivirus program stopped " + shown + " from starting. Check " + kWhere +
		       ", allow the file, or run the VP64 patch installer again.";
	default: return std::string();
	}
}

// ------------------------------------------------------------------------------- ticket 5494: Vox Populi's data files
namespace
{
std::string g_vpCp, g_vpRelease, g_vpModinfo;   // SetVpData's (set at boot, before any report)
}  // namespace

std::string VpDataLine(const std::string& cpDir, const std::string& release, const std::string& modinfo)
{
	return VpData::Line(U8::Wide(cpDir), release, modinfo);   // ticket 5938: one source with the server's reports
}

void SetVpData(const std::string& cpDir, const std::string& release, const std::string& modinfo)
{
	g_vpCp = cpDir;
	g_vpRelease = release;
	g_vpModinfo = modinfo;
}

bool Root(std::wstring* out)
{
	std::wstring cfg;
	if (!ProxySession::ConfigIniPath(&cfg)) return false;
	const size_t cut = cfg.find_last_of(L"\\/");
	if (cut == std::wstring::npos) return false;
	*out = cfg.substr(0, cut) + L"\\VP64\\reports";
	return true;
}

// ================================================================================================ the report
// Ticket 5928: the folders of this process's reports without a box of their own, and the newest folder with a box; one
// Write at a time (route S's report thread and a failed call's thread may write at once). A spin lock: the toolchain's
// headers predate SRWLOCK, and reports are rare.
// Ticket 5945: a Write may never end (a fault inside it while the crash filter runs, its thread ended by a process's exit),
// so nobody waits for it without a limit. After kWriteWaitMs, or at once on the thread that holds the turn itself, the
// report is written without the turn: into its own folder (CreateDirectory gives each one its own), touching neither the two
// variables below nor the other report's files. Only the carrying is left out, and one line says so. The turn is never
// taken from its holder, who may be slow and alive. Reports took 0.1 to 0.4 s (2026-11 and 12).
namespace
{
const DWORD kWriteWaitMs = 5000;
volatile LONG g_writeBusy = 0;   // the thread id of the Write that has the turn; 0 = free
class WriteTurn
{
public:
	WriteTurn() : m_me((LONG)GetCurrentThreadId()), m_mine(false)
	{
		const DWORD t0 = GetTickCount();
		for (;;)
		{
			const LONG holder = InterlockedCompareExchange(&g_writeBusy, m_me, 0);
			m_mine = holder == 0;
			if (m_mine || holder == m_me || GetTickCount() - t0 >= kWriteWaitMs) return;
			Sleep(1);
		}
	}
	~WriteTurn()   // also when an exception leaves Write's own frame (ticket 6048: Write catches them itself)
	{
		if (m_mine) InterlockedExchange(&g_writeBusy, 0);
	}
	bool Mine() const { return m_mine; }

private:
	WriteTurn(const WriteTurn&);
	WriteTurn& operator=(const WriteTurn&);
	const LONG m_me;
	bool m_mine;
};
std::vector<std::wstring> g_noBoxDirs;
std::wstring g_lastBoxDir;
const size_t kNoBoxMax = 4;   // the first four are carried; route S writes one per process

std::wstring LeafW(const std::wstring& d)
{
	const size_t cut = d.find_last_of(L"\\/");
	return cut == std::wstring::npos ? d : d.substr(cut + 1);
}

// Copies <from>\report.txt to <to>\<name>; the text was scrubbed when it was written.
bool CarryReport(const std::wstring& from, const std::wstring& to, const std::wstring& name, DWORD* err)
{
	if (CopyFileW((from + L"\\report.txt").c_str(), (to + L"\\" + name).c_str(), TRUE)) return true;
	*err = GetLastError();
	return false;
}

// How far WriteOne came (ticket 6048): what Write may still do when an exception (std::bad_alloc) left it
enum
{
	kNoFolder = 0,   // no folder of this call's own was made
	kFolderMade,     // *dir is the folder this call made; report.txt is not written yet
	kReportWritten   // report.txt is written whole
};
bool WriteOne(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines, bool carry,
              int* reached);
// Write's body while it holds the turn (mine) or after its wait (not mine)
bool WriteTurnHeld(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines, bool mine,
                   int* reached);

// Ticket 6048: pushes "<plain><path>" (scrubbed), else <plain> alone, or nothing when there is no memory for either
void TryLine(std::vector<std::string>* lines, const char* plain, const std::wstring* withPath)
{
	try
	{
		lines->push_back(withPath ? Scrub(std::string(plain) + ProxySession::Utf8(*withPath)) : std::string(plain));
		return;
	}
	catch (const std::exception&)
	{
	}
	try
	{
		if (withPath) lines->push_back(plain);
	}
	catch (const std::exception&)
	{
	}
}

// Ticket 6048 (6042's rule for the server's writer, srv_exe_crash.cpp WriteReport): when there is no memory for the whole
// report, report.txt still names the stage and the code. Fixed words; of the stage and the code only letters, digits and
// . _ - : ( ) and blanks are kept, at most 80 bytes each, so nothing in it needs the scrub; it still goes through Scrub
// when there is memory for that. Nothing on the way to the file needs the heap.
void KeepPlain(const std::string& s, char* out, size_t n)
{
	size_t o = 0;
	for (size_t i = 0; i < s.size() && o + 1 < n && o < 80; ++i)
	{
		const char c = s[i];
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' ||
		    c == ':' || c == '(' || c == ')' || c == ' ')
			out[o++] = c;
	}
	out[o] = 0;
}

bool ShortReport(const Input& in, const std::wstring& dir, DWORD* err)
{
	wchar_t path[1024];
	if (_snwprintf_s(path, sizeof(path) / sizeof(path[0]), _TRUNCATE, L"%ls\\report.txt", dir.c_str()) < 0)
	{
		*err = ERROR_FILENAME_EXCED_RANGE;
		return false;
	}
	char stage[96], code[96], text[640];
	KeepPlain(in.stage, stage, sizeof(stage));
	KeepPlain(in.code, code, sizeof(code));
	_snprintf_s(text, sizeof(text), _TRUNCATE,
	            "VP64 error report (Vox Populi 64-bit patch)\r\nwritten by the proxy\r\n\r\n[failure]\r\nstage: %s\r\ncode: %s\r\n\r\n"
	            "There was not enough memory for the rest of this report.\r\n",
	            stage, code);
	const char* bytes = text;
	std::string scrubbed;
	try
	{
		scrubbed = Scrub(text);
		bytes = scrubbed.c_str();
	}
	catch (const std::exception&)
	{
	}
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		return false;
	}
	const DWORD n = (DWORD)strlen(bytes);
	DWORD w = 0;
	const BOOL ok = WriteFile(h, bytes, n, &w, NULL);
	*err = ok ? 0 : GetLastError();
	CloseHandle(h);
	return ok && w == n;
}

// What Write returns after an exception left WriteOne at `reached` (ticket 6048).
bool AfterException(const Input& in, const std::wstring* dir, std::vector<std::string>* lines, int reached)
{
	if (reached == kReportWritten) return true;   // the failure came after report.txt: the report is whole
	if (reached == kNoFolder)
	{
		TryLine(lines, "report: FAILED: not enough memory for the report; no report", NULL);
		return false;
	}
	DWORD err = 0;
	if (ShortReport(in, *dir, &err))
	{
		TryLine(lines, "report: LOUD: not enough memory for the whole report: a short report.txt with the stage and the code is written to ",
		        dir);
		return true;
	}
	char b[160];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "report: FAILED: not enough memory for the whole report, and the short report.txt "
	            "could not be written (error %lu) to ", err);
	TryLine(lines, b, dir);
	return false;
}
}  // namespace

bool Write(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines)
{
	const WriteTurn turn;
	int reached = kNoFolder;
	try
	{
		return WriteTurnHeld(in, root, dir, lines, turn.Mine(), &reached);
	}
	catch (const std::exception&)   // ticket 6048: no memory (std::bad_alloc); the caller's popup follows whatever happens here
	{
	}
	const bool ok = AfterException(in, dir, lines, reached);
	if (ok && reached == kFolderMade && turn.Mine())   // a short report is carried as a whole one would be
	{
		try
		{
			if (!in.noBox)
				g_lastBoxDir = *dir;
			else if (g_noBoxDirs.size() < kNoBoxMax)
				g_noBoxDirs.push_back(*dir);
		}
		catch (const std::exception&)
		{
		}
	}
	return ok;
}

namespace
{
bool WriteTurnHeld(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines, bool mine,
                   int* reached)
{
	if (!mine)
	{
		lines->push_back("report: another report of this game was not finished: this one is written beside it, and neither is "
		                 "copied into the other's folder");
		return WriteOne(in, root, dir, lines, false, reached);
	}
	const bool ok = WriteOne(in, root, dir, lines, true, reached);
	if (ok && in.noBox)
	{
		if (!g_lastBoxDir.empty())
		{
			// the box of another report of this process came first: its folder gets this report too
			const std::wstring nm = L"later-report-" + LeafW(*dir) + L".txt";
			DWORD err = 0;
			if (CarryReport(*dir, g_lastBoxDir, nm, &err))
				lines->push_back(Scrub("report: no box of its own: report.txt copied as " + ProxySession::Utf8(nm) + " into " +
				                       ProxySession::Utf8(g_lastBoxDir) + ", the folder of the box before it"));
			else
				lines->push_back(Scrub(Fmt("report: no box of its own: report.txt could not be copied into %s (error %lu)",
				                           ProxySession::Utf8(g_lastBoxDir).c_str(), err)));
		}
		if (g_noBoxDirs.size() < kNoBoxMax) g_noBoxDirs.push_back(*dir);
	}
	else if (ok)
		g_lastBoxDir = *dir;
	return ok;
}
}  // namespace

void ForgetCarriedForTest()
{
	g_noBoxDirs.clear();
	g_lastBoxDir.clear();
	InterlockedExchange(&g_writeBusy, 0);   // a test's stuck Write may have left it taken
}

namespace
{
// Ticket 6048: a file there was no memory for is named, as the server's writer names one (srv_exe_crash.cpp)
void LeftOutForMemory(std::vector<std::string>* attached, const std::string& shown)
{
	attached->push_back(Scrub("(not attached: " + shown + ": not enough memory)"));
}

// carry: this Write has the turn, so the folders kept for the carrying may be read (ticket 5945)
// Ticket 6048: it may throw (no memory); Write catches that, *reached says how far it came. A file there is no memory for
// is left out by name.
bool WriteOne(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines, bool carry,
              int* reached)
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	wchar_t name[64];
	_snwprintf_s(name, 64, _TRUNCATE, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
	             t.wSecond);
	*dir = root + L"\\" + name;
	DWORD err = 0;
	if (!MakeDirsW(root, &err))
	{
		lines->push_back(Scrub(Fmt("report: FAILED: the reports folder %s cannot be created (error %lu); no report",
		                           ProxySession::Utf8(root).c_str(), err)));
		return false;
	}
	bool made = false;
	for (int n = 1; n < 100 && !made; ++n)
	{
		std::wstring d = root + L"\\" + name;
		if (n > 1)
		{
			wchar_t suf[16];
			_snwprintf_s(suf, 16, _TRUNCATE, L"-%d", n);
			d += suf;
		}
		if (CreateDirectoryW(d.c_str(), NULL))
		{
			dir->swap(d);   // ticket 6048: no allocation between the folder made and *reached
			*reached = kFolderMade;
			made = true;
		}
		else if (GetLastError() != ERROR_ALREADY_EXISTS)
		{
			err = GetLastError();
			break;
		}
	}
	if (!made)
	{
		lines->push_back(Scrub(Fmt("report: FAILED: no report folder can be created under %s (error %lu); no report",
		                           ProxySession::Utf8(root).c_str(), err)));
		return false;
	}
	const std::wstring& d = *dir;
	std::vector<std::string> attached;
	if (!in.summary.empty())
	{
		if (WriteAll(d + L"\\popup-summary.txt", Scrub(in.summary) + "\r\n", &err))
			attached.push_back("popup-summary.txt: the popup's summary line");
		else
			lines->push_back(Fmt("report: popup-summary.txt could not be written (error %lu)", err));
	}

	// the logs' tails; issue 0186: server.log's last FAILED or LOUD line is quoted under [failure]
	std::string serverLine;  // "" = no server.log among the tails
	std::string serverWhy;   // ticket 0511: the server's own reason for its end ("" = none)
	for (size_t i = 0; i < in.tails.size(); ++i)
	try
	{
		std::string why;
		const std::string text = Tail(in.tails[i], kTailBytes, &why);
		const bool serverLog = _stricmp(BaseName(in.tails[i]).c_str(), "server.log") == 0;
		if (text.empty() && !why.empty())
		{
			attached.push_back(Scrub(Fmt("(not attached: %s %s)", in.tails[i].c_str(), why.c_str())));
			if (serverLog) serverLine = "(server.log " + why + ")";
			continue;
		}
		const std::string scrubbed = Scrub(text);
		if (serverLog)
		{
			serverLine = LastFailureLine(scrubbed, kFailLineMax);  // scrubbed before the clip (see the header)
			if (serverLine.empty())
				serverLine = Fmt("(none in the last %u KB of server.log)", (unsigned)(kTailBytes / 1024));
			serverWhy = ServerReason(scrubbed, kReasonMax);  // scrubbed before the clip, as above
		}
		std::string nm = BaseName(in.tails[i]) + ".tail.txt";
		if (GetFileAttributesW((d + L"\\" + ProxySession::Widen(nm)).c_str()) != INVALID_FILE_ATTRIBUTES)
			nm = Fmt("%u-", (unsigned)i) + nm;
		if (WriteAll(d + L"\\" + ProxySession::Widen(nm), scrubbed, &err))
			attached.push_back(Scrub(Fmt("%s: the last %u KB of %s", nm.c_str(), (unsigned)(kTailBytes / 1024),
			                             in.tails[i].c_str())));
		else
			lines->push_back(Fmt("report: %s could not be written (error %lu)", nm.c_str(), err));
	}
	catch (const std::exception&)
	{
		LeftOutForMemory(&attached, in.tails[i]);   // ticket 6048
	}
	// ticket 0858: the compositor's log (its overlay, shadow and other taps' install lines) when no tail names it
	std::string compositeLine;  // its last FAILED or LOUD line ("" = no compositor log)
	{
		bool listed = false;
		for (size_t i = 0; i < in.tails.size(); ++i)
			listed = listed || _strnicmp(BaseName(in.tails[i]).c_str(), "shell_composite", 15) == 0;
		const std::wstring cl = listed ? std::wstring() : ShellCompositeLog();
		if (!cl.empty())
		try
		{
			std::string text;
			bool cut = false;
			const std::string shown = ProxySession::Utf8(cl);
			if (!ReadCappedW(cl, kTailBytes, text, &cut, &err))
			{
				attached.push_back(Scrub(Fmt("(not attached: %s cannot be read (error %lu))", shown.c_str(), err)));
				compositeLine = Fmt("(shell_composite.log cannot be read, error %lu)", err);
			}
			else
			{
				const std::string scrubbed = Scrub(text);
				compositeLine = LastFailureLine(scrubbed, kFailLineMax);  // scrubbed before the clip, as server.log's
				if (compositeLine.empty())
					compositeLine = Fmt("(none in the last %u KB of shell_composite.log)", (unsigned)(kTailBytes / 1024));
				const std::wstring nm = L"shell_composite.log.tail.txt";
				if (WriteAll(d + L"\\" + nm, scrubbed, &err))
					attached.push_back(Scrub(Fmt("shell_composite.log.tail.txt: the last %u KB of %s", (unsigned)(kTailBytes / 1024),
					                             shown.c_str())));
				else
					lines->push_back(Fmt("report: shell_composite.log.tail.txt could not be written (error %lu)", err));
			}
		}
		catch (const std::exception&)
		{
			LeftOutForMemory(&attached, ProxySession::Utf8(cl));   // ticket 6048
		}
	}
	// small text files copied whole (scrubbed)
	std::vector<std::wstring> copies = in.copiesW;
	for (size_t i = 0; i < in.copies.size(); ++i) copies.push_back(ProxySession::Widen(in.copies[i]));
	// ticket 0858 (MC #20456; 0861 reads it): the game's GraphicsSettingsDX11.ini beside config.ini, whole (its levels,
	// OverlayLevel among them, decide the descriptions of the EXE's targets the taps check), when it exists and no
	// caller listed it
	{
		std::wstring cfg;
		if (ProxySession::ConfigIniPath(&cfg))
		{
			const size_t cut = cfg.find_last_of(L"\\/");
			const std::wstring gfx = (cut == std::wstring::npos ? std::wstring() : cfg.substr(0, cut + 1)) +
			                         L"GraphicsSettingsDX11.ini";
			bool listed = false;
			for (size_t i = 0; i < copies.size(); ++i)
				listed = listed || _wcsicmp(BaseNameW(copies[i]).c_str(), L"GraphicsSettingsDX11.ini") == 0;
			if (!listed && GetFileAttributesW(gfx.c_str()) != INVALID_FILE_ATTRIBUTES) copies.push_back(gfx);
		}
	}
	for (size_t i = 0; i < copies.size(); ++i)
	try
	{
		std::string text;
		bool cut = false;
		const std::string shown = ProxySession::Utf8(copies[i]);
		if (!ReadCappedW(copies[i], kCopyMax, text, &cut, &err))
		{
			attached.push_back(Scrub(Fmt("(not attached: %s cannot be read, error %lu)", shown.c_str(), err)));
			continue;
		}
		if (!cut) CleanText::ToUtf8Bytes(&text, CleanText::Utf16Form(text));   // ticket 6042: a UTF-16 file is not seen by the scrub
		std::wstring nm = BaseNameW(copies[i]);
		if (GetFileAttributesW((d + L"\\" + nm).c_str()) != INVALID_FILE_ATTRIBUTES)
			nm = ProxySession::Widen(Fmt("%u-", (unsigned)i)) + nm;
		if (WriteAll(d + L"\\" + nm, Scrub(text), &err))
			attached.push_back(Scrub(ProxySession::Utf8(nm) + ": a copy of " + shown + (cut ? " (its last 256 KB)" : "")));
		else
			lines->push_back(Fmt("report: a copy of %s could not be written (error %lu)", ProxySession::Utf8(nm).c_str(), err));
	}
	catch (const std::exception&)
	{
		LeftOutForMemory(&attached, ProxySession::Utf8(copies[i]));   // ticket 6048
	}
	// ticket 5928: the reports of this process that opened no box of their own (route S after the server's end)
	if (!carry)
		attached.push_back("(another report of this game was not finished when this one was written: its folder, if any, is beside this "
		                   "one, and earlier reports without a box are not copied here)");
	for (size_t i = 0; carry && i < g_noBoxDirs.size() && !in.noBox; ++i)
	try
	{
		const std::wstring nm = L"earlier-report-" + LeafW(g_noBoxDirs[i]) + L".txt";
		if (CarryReport(g_noBoxDirs[i], d, nm, &err))
			attached.push_back(Scrub(ProxySession::Utf8(nm) + ": the report written before this one in this game, which opened "
			                                                  "no box of its own (" + ProxySession::Utf8(g_noBoxDirs[i]) + ")"));
		else
			attached.push_back(Scrub(Fmt("(not attached: %s\\report.txt, written before this one without a box, cannot be "
			                             "copied, error %lu)", ProxySession::Utf8(g_noBoxDirs[i]).c_str(), err)));
	}
	catch (const std::exception&)
	{
		LeftOutForMemory(&attached, ProxySession::Utf8(g_noBoxDirs[i]) + "\\report.txt");   // ticket 6048
	}
	// The server's own minidump (issue 3522) is NOT copied (MC #577, issue 3523): reports are public GitHub issues (D122),
	// and a dump holds the game state and strings that may name the user. report.txt names it, its size and time.
	std::vector<std::string> dumps;
	if (!in.runDir.empty())
	{
		WIN32_FIND_DATAW fd;
		const std::wstring run = ProxySession::Widen(in.runDir);
		HANDLE h = FindFirstFileW((run + L"\\*.dmp").c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
				FILETIME lt;
				SYSTEMTIME st;
				memset(&st, 0, sizeof(st));
				if (FileTimeToLocalFileTime(&fd.ftLastWriteTime, &lt)) FileTimeToSystemTime(&lt, &st);
				try
				{
					dumps.push_back(Scrub(Fmt("%s\\%s: %I64u bytes, written %04u-%02u-%02u %02u:%02u:%02u (local time)",
					                          in.runDir.c_str(), ProxySession::Utf8(fd.cFileName).c_str(),
					                          ((unsigned __int64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow, st.wYear,
					                          st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond)));
				}
				catch (const std::exception&)   // ticket 6048: the search is closed; Write writes the short report
				{
					FindClose(h);
					throw;
				}
			} while (FindNextFileW(h, &fd));
			FindClose(h);
		}
	}

	// report.txt
	const bool part = !in.stoppedPart.empty() && !in.d33 && !in.bootEnded;   // ticket 5869
	std::string r;
	r += "VP64 error report (Vox Populi 64-bit patch)\n";   // decision D119, issue 3521; no ids in the text (ticket 0859)
	r += Fmt("written %04u-%02u-%02u %02u:%02u:%02u (local time)\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
	         t.wSecond);
	r += "folder: " + ProxySession::Utf8(d) + "\n";
	if (in.stage == "multiplayer-host")   // ticket 5836: the host of a joined network game does not run this DLL
		r += std::string("\nThe host of the multiplayer game you joined does not run the same patch and modpack as you (their game\n"
		                 "settings are those of the game without Vox Populi), so you and the host would have played two different\n"
		                 "games. This is not a failure of the patch, and nothing was changed. ") +
		     (in.d33 ? "The game was ended when the host\nstarted it: start the game again and join a host who runs the same patch "
		               "and modpack.\n"
		             : "Please leave that game; you can join\nanother one at once.\n");
	else if (in.nonFatal || part)   // ticket 0487: a failure the game goes on after (the stage names what was not done)
		r += "\nA part of the 64-bit patch could not do its work; the game went on with the 64-bit patch (see [failure]\n"
		     "for what was left undone). Please send this folder in (the popup says where).\n";
	else if (in.stage == "off-switch")   // ticket 0635 (MC #9080): the patch switched off with config.ini in its form
		r += "\nThe patch is switched off, but config.ini was still in the form the patch uses, so the game was ended before "
		     "it drew a broken map; config.ini is put back to your own settings and the next start is the normal game.\n";
	else if (in.stage == "exe-not-dx11")   // ticket 0863: the DX9 or Touch EXE of a supported build; not a failure
		r += Fmt("\nThe game was started in its DirectX 9 or Touch version, and the 64-bit patch runs only in the DirectX 11\n"
		         "version. This is not a failure of the patch, and nothing was changed: the patch stays on, and the next\n"
		         "start of the DirectX 11 version uses it. %s There is nothing to send in.\n",
		         in.d33 ? "This start was ended before the map appeared, because with the patch's settings this version of\n"
		                  "the game would have drawn no terrain."
		                : "This game went on as the normal 32-bit game.");
	else if (in.stage == "multiplayer")   // ticket 5367: another machine of a network game is not on the 64-bit patch
		r += "\nA player in this network multiplayer game is not running the 64-bit patch (or has it switched off): their\n"
		     "game sent a check that only the normal 32-bit game sends, and the 64-bit patch cannot answer it, so the game\n"
		     "was ended before it could crash. Games that mix players with and without the patch are not supported yet:\n"
		     "play with the 64-bit patch on every machine or on none. The patch stays on: the next start uses the 64-bit\n"
		     "patch again, unless \"Remove 64bit patch\" was chosen in the popup (helper.log in this folder says which). If\n"
		     "every player in this game does run the 64-bit patch, please send this folder in (the popup says where).\n";
	else if (in.bootEnded && in.stage == "fallback-dll")   // ticket 0721: the 32-bit DLL could not be loaded
		r += "\nThe game's own 32-bit DLL, which the patch loads in place of its 64-bit part, could not be loaded (see\n"
		     "[failure]), so there was no game to start and the game was ended at once. The installation is partial or\n"
		     "damaged (a file missing, or taken away by an antivirus program): install the patch again. Please send this\n"
		     "folder in (the popup says where).\n";
	else if (in.bootEnded)   // ticket 0721: the 64-bit boot failed and no 32-bit DLL was there to go on with
		r += "\nThe 64-bit part of the patch failed at the start of the game (see [failure]) and there was no 32-bit DLL\n"
		     "to go on with, so the game was ended at once. The patch stays on: the next start uses the 64-bit patch\n"
		     "again, unless \"Remove 64bit patch\" was chosen in the popup (helper.log in this folder says which). Please\n"
		     "send this folder in (the popup says where).\n";
	else if (in.stage == "exe-build" && in.d33)   // ticket 0588: kept switched off after it (D240, ticket 0682)
		r += "\nThe 64-bit part of the patch failed while the game ran with the patch's memory settings, so the game was\n"
		     "ended (the 32-bit game cannot play under them). The patch is switched off and your own settings are put back\n"
		     "until you switch it on again; the next start is the stock game. Please send this folder in (the popup says\n"
		     "where).\n";
	else if (in.d33)   // D240 (ticket 0682): the patch stays on unless the player chose "Remove 64bit patch"
		r += "\nThe 64-bit part of the patch failed while the game ran with the patch's memory settings, so the game was\n"
		     "ended (the 32-bit game cannot play under them). The patch stays on: the next start uses the 64-bit patch\n"
		     "again, unless \"Remove 64bit patch\" was chosen in the popup (helper.log in this folder says which). Please\n"
		     "send this folder in (the popup says where).\n";
	else
		r += "\nThe 64-bit part of the patch failed. At the start of a game the game went on as the stock game (the 32-bit\n"
		     "DLL); in a game the server's end ended the game. Please send this folder in (the popup says where).\n";
	if (!in.advice.empty()) r += "\nWhat to do: " + in.advice + "\n";   // ticket 5212: the likely cause and the remedy
	r += "\n[failure]\n";
	r += "stage: " + in.stage + "\n";
	r += "code: " + in.code + "\n";
	if (part) r += "stopped part: " + in.stoppedPart + "\n";   // ticket 5869: vp64helper's first line is made from it
	for (size_t i = 0; i < in.details.size(); ++i) r += in.details[i] + "\n";
	if (!serverLine.empty()) r += "server.log, last FAILED or LOUD line: " + serverLine + "\n";
	if (!compositeLine.empty()) r += "shell_composite.log, last FAILED or LOUD line: " + compositeLine + "\n";   // 0858
	// ticket 0511: vp64helper shows this line first in its popup (the stage and code above move to its details)
	if (!serverWhy.empty()) r += "server's reason: " + serverWhy + "\n";
	r += "\n[patch]\n";
	r += "proxy: " + in.patch + "\n";
	r += "pack release: " + (in.packRelease.empty() ? std::string("(no manifest read)") : in.packRelease) + "\n";
	// ticket 5829: the VP64 release, from VP64-NOTICE.txt beside this DLL; no line when there is none to read
	r += VpReleaseName::FolderLine(VpReleaseName::FolderOfModule((const void*)&Fmt));
	r += "\n[hashes] (SHA-256 found; expected = the pack's manifest)\n";
	for (size_t i = 0; i < in.hashes.size(); ++i)
	{
		const Hashed& hh = in.hashes[i];
		std::string got, why;
		bool ok = false;
		try
		{
			ok = ProxyPack::Sha256File(hh.path, got, why, NULL);
		}
		catch (const std::exception&)
		{
			why = "not enough memory";   // ticket 6048
		}
		r += hh.label + ": " + hh.path + "\n";
		r += "  found:    " + (ok ? got : "(" + why + ")") + "\n";
		if (!hh.expected.empty())
			r += "  expected: " + hh.expected + (hh.expectedNote.empty() ? "" : " (" + hh.expectedNote + ")") +
			     (ok ? (got == hh.expected ? "  [match]" : "  [MISMATCH]") : "") + "\n";
		else if (!hh.expectedNote.empty())
			r += "  expected: " + hh.expectedNote + "\n";
	}
	r += "\n[session]\n";
	for (size_t i = 0; i < in.session.size(); ++i) r += in.session[i] + "\n";
	r += "\n[exe]\n" + ExeText();
	r += "\n[mods] (activated, from the game's mods database)\n";
	// ticket 5494: whether Vox Populi's files are those of the release its DLL belongs to (vp64helper's save-mods popup
	// reads this line)
	if (!g_vpCp.empty()) r += VpDataLine(g_vpCp, g_vpRelease, g_vpModinfo) + "\n";
	r += in.mods.empty() ? "(not read: " + in.modsWhy + ")\n" : in.mods;
	r += "\n[system]\n";
	{
		// ticket 0953 (D338): the first line of [system], from the pack's manifest the report attaches (the caller lists
		// <x64 dir>\manifest.json among the copies)
		std::wstring manifest;
		for (size_t i = 0; i < copies.size() && manifest.empty(); ++i)
			if (_wcsicmp(BaseNameW(copies[i]).c_str(), L"manifest.json") == 0) manifest = copies[i];
		r += VpBuildOrigin::FileLine(manifest);
	}
	r += SystemText();
	r += AdapterText(in.runDir);   // ticket 0942
	r += "\n[attachments] (in this folder)\n";
	for (size_t i = 0; i < attached.size(); ++i) r += attached[i] + "\n";
	if (attached.empty()) r += "(none)\n";
	r += "\n[server minidump] (not in this folder)\n";
	if (dumps.empty())
		r += "(none: the server wrote no minidump of itself)\n";
	else
	{
		for (size_t i = 0; i < dumps.size(); ++i) r += dumps[i] + "\n";
		r += "The server wrote this minidump when it crashed. It is NOT in this folder: it holds your game state and\n"
		     "may hold paths with your Windows user name, and reports are public. Do not attach it to a public issue; the\n"
		     "developers may ask for it.\n";
	}
	r += "\n[left out]\n"
	     "Your Steam id, computer name and Windows user name (every path is written relative to %USERPROFILE%), e-mail and\n"
	     "IP addresses where the patch recognises them (one that looks like a version number may stay), your saves, any dump\n"
	     "of the game's own process, and the server's minidump (named above, not copied). Steam names are not taken out.\n";
	if (!WriteAll(d + L"\\report.txt", Crlf(Scrub(r)), &err))
	{
		lines->push_back(Scrub(Fmt("report: FAILED: %s\\report.txt could not be written (error %lu)",
		                           ProxySession::Utf8(d).c_str(), err)));
		return false;
	}
	*reached = kReportWritten;
	lines->push_back(Scrub(Fmt("report: written to %s (report.txt and %u attachment line(s))", ProxySession::Utf8(d).c_str(),
	                           (unsigned)attached.size())));
	return true;
}
}  // namespace

// ================================================================================================ ticket 5414
// The shared tail of the non-fatal reports: the lines and their order are those of the inline tails it replaces
// (proxy_ui_bridge_rt.cpp WriteUiDrawReport, the four route S parts' ReportThread; the unit test compares them).
// Ticket 6048: one line "<prefix>: <a><b><c>" to the sink; without the memory to join them, the line from a buffer on the
// stack (cut at 2 KB). Nothing leaves it.
namespace
{
void SinkLine(const NonFatalSink& sink, const char* a, const std::string& b, const char* c)
{
	if (!sink.log) return;
	const char* prefix = sink.prefix ? sink.prefix : "";
	std::string s;
	char buf[2048];
	const char* text = buf;
	try
	{
		s = std::string(prefix) + ": " + a + b + c;
		text = s.c_str();
	}
	catch (const std::exception&)
	{
		_snprintf_s(buf, sizeof(buf), _TRUNCATE, "%s: %s%s%s", prefix, a, b.c_str(), c);
	}
	try
	{
		sink.log(text);
	}
	catch (const std::exception&)
	{
	}
}
}  // namespace

// Ticket 6048: no exception leaves it: the popup is started after a report written whole, a short one, or none.
bool ReportNonFatal(Input in, const std::string& proxyDir, const std::string& optionsIni, const NonFatalSink& sink)
{
	in.nonFatal = true;
	in.d33 = false;
	std::wstring root, dir;
	std::vector<std::string> lines;
	bool rootOk = false;
	try
	{
		rootOk = Root(&root);
		if (!rootOk) lines.push_back("report: FAILED: the Documents folder could not be found; no report");
	}
	catch (const std::exception&)
	{
		TryLine(&lines, "report: FAILED: not enough memory for the report; no report", NULL);
	}
	if (rootOk) Write(in, root, &dir, &lines);   // no exception leaves Write (ticket 6048)
	for (size_t i = 0; i < lines.size(); ++i) SinkLine(sink, "", lines[i], "");
	if (in.noBox)   // ticket 5510: no popup (route S after the server's end, ticket 5928)
	{
		if (sink.noBoxLine) SinkLine(sink, sink.noBoxLine, std::string(), "");
		if (sink.flush) sink.flush();
		return false;
	}
	std::string helperLine;
	bool started = false;
	try
	{
		if (dir.empty()) dir = root;
		started = (sink.startHelper ? sink.startHelper : ProxySession::StartHelper)(
		    ProxySession::Widen(proxyDir), L"popup", dir, optionsIni.empty() ? std::wstring() : ProxySession::Widen(optionsIni),
		    &helperLine);
	}
	catch (const std::exception&)
	{
		started = false;
		helperLine.clear();
		SinkLine(sink, sink.popupFailed ? sink.popupFailed : "", std::string(),
		         "helper: not started: not enough memory; the game goes on (non-fatal)");
		if (sink.flush) sink.flush();
		return false;
	}
	const char* failed = started ? "" : (sink.popupFailed ? sink.popupFailed : "");
	std::string shown;
	bool scrubbed = false;
	try
	{
		shown = Scrub(helperLine);
		scrubbed = true;
	}
	catch (const std::exception&)
	{
	}
	if (scrubbed)
		SinkLine(sink, failed, shown, "; the game goes on (non-fatal)");
	else
		SinkLine(sink, failed, std::string(),
		         started ? "helper: started (its line is left out: not enough memory); the game goes on (non-fatal)"
		                 : "helper: not started (its line is left out: not enough memory); the game goes on (non-fatal)");
	if (sink.flush) sink.flush();
	return started;
}
}  // namespace ProxyReport
