// vp_commit.h - ticket 5662 (from 5659, fork #99): the system's commit charge and limit and the page file setting, one
// line beside the physical memory line of two reports. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: fork #99's tap failed with MapViewOfFile error 1455 (ERROR_COMMITMENT_LIMIT, the system's commit limit), and the
// report bundle had no commit numbers, so who held the commit stayed [I] (research/06-tooling-and-workflows/
// known-crash-causes.md K80). Callers, each in its [system] section, right after its "memory: physical" line:
//   proxy/src/proxy_report.cpp   the error report (in the EXE)
//   proxy/helper/vp64helper.cpp  the diagnostic report (`vp64helper report`, after the game)
// The line:
//   commit: charge X MB of limit Y MB (page file: <setting>)
// X = ullTotalPageFile - ullAvailPageFile, Y = ullTotalPageFile (GlobalMemoryStatusEx: the commit limit is physical
// memory plus the page files' current size; a job object's limit, where smaller, takes its place). <setting> comes from
// the registry value HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management\PagingFiles (REG_MULTI_SZ,
// one "<path> [initial MB] [maximum MB]" per page file), one entry per page file, joined with ", ":
//   "?:\pagefile.sys"              -> system managed          (Windows manages the size on every drive)
//   "C:\pagefile.sys" or "... 0 0" -> system managed on C:
//   "C:\pagefile.sys 4096 4096"    -> fixed 4096 MB on C:
//   "C:\pagefile.sys 2048 8192"    -> 2048 to 8192 MB on C:
//   no entry (an empty value)      -> none
//   an entry this does not read    -> not understood
// Only the drive letter is printed, never the folder or the file name (privacy). A value that cannot be read gives
// "not readable (error N)"; GlobalMemoryStatusEx failing leaves the caller's whole memory block out, as before.
//
// advapi32 is resolved by name at run time (the proxy's import list does not change). Header only, included by relative
// path (no builder's include path changes). C++ of the helper's and the proxy's toolchain (VC9's headers, no C++11
// library) and of the server's.
#pragma once

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string>

namespace VpCommit
{
inline std::string Fmt(const char* fmt, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	return b;
}

// at most this many page file entries are described; the rest are counted ("and N more")
const int kMaxEntries = 8;

// Reads a decimal number at s[i..] (no sign); false when there is no digit or it does not fit 32 bits.
inline bool ReadNumber(const std::string& s, size_t& i, unsigned long& out)
{
	if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
	unsigned long long v = 0;
	while (i < s.size() && s[i] >= '0' && s[i] <= '9')
	{
		v = v * 10 + (unsigned)(s[i] - '0');
		if (v > 0xFFFFFFFFull) return false;
		++i;
	}
	out = (unsigned long)v;
	return true;
}

// One PagingFiles entry, described without its path: see the header comment.
inline std::string EntryText(const std::string& e)
{
	// the drive: the character before the first ':' (a "\??\" prefix is allowed)
	const size_t colon = e.find(':');
	if (colon == std::string::npos || colon == 0) return "not understood";
	char drive = e[colon - 1];
	if (drive >= 'a' && drive <= 'z') drive = (char)(drive - 'a' + 'A');
	const bool all = drive == '?';
	if (!all && !(drive >= 'A' && drive <= 'Z')) return "not understood";
	// the sizes: after the path, which ends at the first blank after the colon
	size_t i = e.find_first_of(" \t", colon);
	unsigned long initial = 0, maximum = 0;
	int numbers = 0;
	while (i != std::string::npos && i < e.size())
	{
		while (i < e.size() && (e[i] == ' ' || e[i] == '\t')) ++i;
		if (i >= e.size()) break;
		unsigned long v = 0;
		if (numbers >= 2 || !ReadNumber(e, i, v)) return "not understood";
		(numbers == 0 ? initial : maximum) = v;
		++numbers;
	}
	if (numbers == 1) return "not understood";
	if (all) return (numbers == 0 || (initial == 0 && maximum == 0)) ? "system managed" : "not understood";
	if (numbers == 0 || (initial == 0 && maximum == 0)) return Fmt("system managed on %c:", drive);
	if (initial == maximum) return Fmt("fixed %lu MB on %c:", initial, drive);
	return Fmt("%lu to %lu MB on %c:", initial, maximum, drive);
}

// The page file setting from PagingFiles' bytes (REG_MULTI_SZ, ANSI); bytes need not end in a terminator.
inline std::string PageFileText(const char* data, size_t bytes)
{
	std::string out;
	int entries = 0, more = 0;
	size_t i = 0;
	while (data && i < bytes)
	{
		size_t j = i;
		while (j < bytes && data[j] != '\0') ++j;
		if (j > i)
		{
			std::string e(data + i, j - i);
			// trim blanks at both ends
			size_t a = 0, b = e.size();
			while (a < b && (e[a] == ' ' || e[a] == '\t')) ++a;
			while (b > a && (e[b - 1] == ' ' || e[b - 1] == '\t' || e[b - 1] == '\r' || e[b - 1] == '\n')) --b;
			if (b > a)
			{
				if (entries < kMaxEntries)
				{
					if (!out.empty()) out += ", ";
					out += EntryText(e.substr(a, b - a));
					++entries;
				}
				else
					++more;
			}
		}
		i = j + 1;  // empty strings (the list's double terminator) are skipped
	}
	if (entries == 0) return "none";
	if (more > 0) out += Fmt(" and %d more", more);
	return out;
}

// The registry functions the read needs; the test's seam. NULL members: the read says advapi32 was not available.
typedef LONG(WINAPI* RegOpenFn)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
typedef LONG(WINAPI* RegQueryFn)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
typedef LONG(WINAPI* RegCloseFn)(HKEY);
struct Reg
{
	RegOpenFn open;
	RegQueryFn query;
	RegCloseFn close;
};

inline const char* MemoryManagementKey() { return "SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management"; }

// The page file setting read through reg: see PageFileText; "not readable (...)" when the key or the value is missing
// or is no REG_MULTI_SZ.
inline std::string ReadPageFileText(const Reg& reg)
{
	if (!reg.open || !reg.query || !reg.close) return "not readable (advapi32 not available)";
	HKEY k = NULL;
	LONG rc = reg.open(HKEY_LOCAL_MACHINE, MemoryManagementKey(), 0, KEY_QUERY_VALUE, &k);
	if (rc != ERROR_SUCCESS) return Fmt("not readable (error %ld)", rc);
	char buf[2048];
	DWORD type = 0, size = sizeof(buf);
	rc = reg.query(k, "PagingFiles", NULL, &type, (LPBYTE)buf, &size);
	reg.close(k);
	if (rc != ERROR_SUCCESS) return Fmt("not readable (error %ld)", rc);
	if (type != REG_MULTI_SZ && type != REG_SZ) return Fmt("not readable (type %lu)", type);
	if (size > sizeof(buf)) size = sizeof(buf);
	return PageFileText(buf, size);
}

// This machine's page file setting, advapi32 resolved by name.
inline std::string ReadPageFileText()
{
	HMODULE adv = LoadLibraryW(L"advapi32.dll");
	Reg reg;
	reg.open = adv ? (RegOpenFn)(void*)GetProcAddress(adv, "RegOpenKeyExA") : NULL;
	reg.query = adv ? (RegQueryFn)(void*)GetProcAddress(adv, "RegQueryValueExA") : NULL;
	reg.close = adv ? (RegCloseFn)(void*)GetProcAddress(adv, "RegCloseKey") : NULL;
	const std::string t = ReadPageFileText(reg);
	if (adv) FreeLibrary(adv);
	return t;
}

// "commit: charge X MB of limit Y MB (page file: <setting>)\n" from GlobalMemoryStatusEx's ullTotalPageFile (the limit)
// and ullAvailPageFile; a charge below zero (avail above total: not seen) is printed as 0.
inline std::string Line(unsigned long long totalPageFile, unsigned long long availPageFile, const std::string& pageFile)
{
	const unsigned long long charge = availPageFile < totalPageFile ? totalPageFile - availPageFile : 0;
	return Fmt("commit: charge %I64u MB of limit %I64u MB (page file: ", charge >> 20, totalPageFile >> 20) + pageFile +
	       ")\n";
}
inline std::string Line(const MEMORYSTATUSEX& ms) { return Line(ms.ullTotalPageFile, ms.ullAvailPageFile, ReadPageFileText()); }
}  // namespace VpCommit
