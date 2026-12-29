// vp_release_name.h - ticket 5829: the name of the installed VP64 release (0.1b10) for the reports, read from the first line of
// VP64-NOTICE.txt, which the installer lays into the patch's folder beside the proxy DLL and vp64helper.exe. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: two releases can ship the same DLL commit (0.1b9 and 0.1b9h1), and the pack's manifest.json names the Vox Populi release
// only, so a report did not say which VP64 release the player runs. tools/installer/notices.py writes the line
//   Vox Populi 64-bit patch <release>, for Vox Populi <version>
// The callers: proxy/src/proxy_report.cpp (the error report's [patch]), proxy/helper/vp64helper.cpp (the diagnostic report's and the
// bug report zip's [patch]), server/src/remote/srv_exe_crash.cpp (the server's exe-crash and dll-fatal reports' [patch]).
//
// No line is added unless a name was read: a notice that is missing (older installs), empty, cut off or of another form leaves the
// report as it was. Only a name and a version of letters, digits, '.', '_' and '-' are ever copied, never other text of the file,
// and no path. Header only, included by relative path; C++ of the proxy's toolchain (VC9's headers); kernel32 only; no exception.
#pragma once

#include <windows.h>
#include <string>

namespace VpReleaseName
{
const size_t kMaxRead = 512;  // the first line is under 150 bytes; the notice itself is about 20 KB
const size_t kMaxName = 64;
const size_t kMaxVersion = 32;

namespace detail
{
inline bool Take(const std::string& s, size_t* at, const char* what)
{
	size_t i = *at;
	for (; *what; ++what, ++i)
		if (i >= s.size() || s[i] != *what) return false;
	*at = i;
	return true;
}
// a run of 1 to max characters of a release's name, a letter or digit first
inline bool Word(const std::string& s, size_t* at, size_t max, std::string* out)
{
	size_t i = *at;
	for (; i < s.size(); ++i)
	{
		const char c = s[i];
		const bool alnum = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
		if (!alnum && (i == *at || (c != '.' && c != '_' && c != '-'))) break;
	}
	if (i == *at || i - *at > max) return false;
	out->assign(s, *at, i - *at);
	*at = i;
	return true;
}
}  // namespace detail

// The release and the Vox Populi version of the notice's first line; false (both empty) for any other text. The line must be whole:
// its end has to be in head.
inline bool FromText(const std::string& head, std::string* name, std::string* version)
{
	std::string n, v;
	size_t at = 0;
	detail::Take(head, &at, "\xEF\xBB\xBF");  // an editor's byte order mark
	const bool ok = detail::Take(head, &at, "Vox Populi 64-bit patch ") && detail::Word(head, &at, kMaxName, &n) &&
	                detail::Take(head, &at, ", for Vox Populi ") && detail::Word(head, &at, kMaxVersion, &v) && at < head.size() &&
	                (head[at] == '\r' || head[at] == '\n');
	*name = ok ? n : std::string();
	*version = ok ? v : std::string();
	return ok;
}

// The report line with its line end, or nothing.
inline std::string Line(const std::string& head)
{
	std::string name, version;
	return FromText(head, &name, &version) ? "VP64 release: " + name + " (for Vox Populi " + version + ")\n" : std::string();
}

// The line for the notice in a folder (its first kMaxRead bytes; any share mode), or nothing.
inline std::string FolderLine(const std::wstring& folder)
{
	if (folder.empty()) return std::string();
	HANDLE h = CreateFileW((folder + L"\\VP64-NOTICE.txt").c_str(), GENERIC_READ,
	                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return std::string();
	char b[kMaxRead];
	DWORD got = 0;
	const BOOL ok = ReadFile(h, b, (DWORD)sizeof(b), &got, NULL);
	CloseHandle(h);
	return ok && got <= sizeof(b) ? Line(std::string(b, got)) : std::string();
}

// The folder of the module (the proxy DLL) that holds this address; empty when it cannot be read.
inline std::wstring FolderOfModule(const void* address)
{
	MEMORY_BASIC_INFORMATION m;
	if (!VirtualQuery(address, &m, sizeof(m)) || !m.AllocationBase) return std::wstring();
	wchar_t p[1024];
	const DWORD n = GetModuleFileNameW((HMODULE)m.AllocationBase, p, 1024);
	if (n == 0 || n >= 1024) return std::wstring();
	const std::wstring s(p, n);
	const size_t cut = s.find_last_of(L"\\/");
	return cut == std::wstring::npos ? std::wstring() : s.substr(0, cut);
}
}  // namespace VpReleaseName
