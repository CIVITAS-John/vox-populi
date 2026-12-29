// vp_data_line.h - tickets 5494 and 5938: the reports' line "Vox Populi data: ...": whether the .modinfo files beside Vox Populi's
// DLL are those of the release the DLL belongs to (5493's rule: tools/installer/vp_releases.py data_check). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One source for both writers of a report, so that the line reads the same whoever wrote it: proxy/src/proxy_report.cpp (every
// report of the proxy; the rule's three forms are described in proxy_report.h at VpDataLine) and server/src/remote/
// srv_exe_crash.cpp (the server's own reports: exe-crash, dll-fatal and the option reports). vp64helper.cpp reads the development
// form from report.txt's [mods] section for the save-mods popup.
//
// The files are read and hashed at the call, never at the start of the game. The line holds folder and file names only (the (1)
// folder's own name, "(2) ..." and the .modinfo files), never a full path. The caller scrubs it like every text of a report.
// Header only, included by relative path; C++ of the proxy's toolchain (VC9's headers) and of the server's; kernel32, and
// bcrypt.dll by name (no import added).
#pragma once

#include <windows.h>
#include <stdio.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace VpData
{
namespace detail
{
typedef std::vector<std::pair<std::string, std::wstring> > Files;   // (folder\file in UTF-8 as shown, path)

inline std::string Utf8(const std::wstring& w)
{
	const int n = w.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
	std::string s(n > 0 ? (size_t)n : 0, '\0');
	if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, NULL, NULL);
	return s;
}

inline std::string Lower(std::string s)   // ASCII
{
	for (size_t i = 0; i < s.size(); ++i)
		if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
	return s;
}

inline std::string Joined(const std::vector<std::string>& v)
{
	std::string s;
	for (size_t i = 0; i < v.size(); ++i) s += (i ? "; " : "") + v[i];
	return s;
}

// The names in dir (folders or files), sorted by their UTF-8 bytes as vp_releases.installed_modinfo sorts them.
inline std::vector<std::pair<std::string, std::wstring> > Names(const std::wstring& dir, bool folders)
{
	std::vector<std::pair<std::string, std::wstring> > out;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return out;
	do
		if (((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == folders)
			out.push_back(std::make_pair(Utf8(fd.cFileName), std::wstring(fd.cFileName)));
	while (FindNextFileW(h, &fd));
	FindClose(h);
	std::sort(out.begin(), out.end());
	return out;
}

inline void ModinfoFiles(const std::wstring& dir, const std::string& folder, Files* out)
{
	static const char kExt[] = ".modinfo";
	const size_t n = sizeof(kExt) - 1;
	const std::vector<std::pair<std::string, std::wstring> > names = Names(dir, false);
	for (size_t i = 0; i < names.size(); ++i)
	{
		const std::string& s = names[i].first;
		if (s.size() > n && Lower(s.substr(s.size() - n)) == kExt)
			out->push_back(std::make_pair(folder + "\\" + s, dir + L"\\" + names[i].second));
	}
}

// SHA-256 as lower-case hex; false when the file cannot be read to its end (or is open for writing elsewhere).
inline bool Sha256(const std::wstring& path, std::string* hex)
{
	typedef LONG(WINAPI * OpenAlgFn)(void**, const wchar_t*, const wchar_t*, ULONG);
	typedef LONG(WINAPI * CreateHashFn)(void*, void**, unsigned char*, ULONG, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * HashDataFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * FinishHashFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * DestroyHashFn)(void*);
	typedef LONG(WINAPI * CloseAlgFn)(void*, ULONG);
	hex->clear();
	HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (f == INVALID_HANDLE_VALUE) return false;
	HMODULE bc = LoadLibraryW(L"bcrypt.dll");
	OpenAlgFn openAlg = bc ? (OpenAlgFn)(void*)GetProcAddress(bc, "BCryptOpenAlgorithmProvider") : NULL;
	CreateHashFn createHash = bc ? (CreateHashFn)(void*)GetProcAddress(bc, "BCryptCreateHash") : NULL;
	HashDataFn hashData = bc ? (HashDataFn)(void*)GetProcAddress(bc, "BCryptHashData") : NULL;
	FinishHashFn finishHash = bc ? (FinishHashFn)(void*)GetProcAddress(bc, "BCryptFinishHash") : NULL;
	DestroyHashFn destroyHash = bc ? (DestroyHashFn)(void*)GetProcAddress(bc, "BCryptDestroyHash") : NULL;
	CloseAlgFn closeAlg = bc ? (CloseAlgFn)(void*)GetProcAddress(bc, "BCryptCloseAlgorithmProvider") : NULL;
	void* alg = NULL;
	void* hash = NULL;
	bool ok = openAlg && createHash && hashData && finishHash && destroyHash && closeAlg &&
	          openAlg(&alg, L"SHA256", NULL, 0) == 0 && createHash(alg, &hash, NULL, 0, NULL, 0, 0) == 0;
	if (ok)
	{
		std::vector<unsigned char> buf(64 * 1024);   // a .modinfo is under 1 MB
		DWORD got = 0;
		do
			ok = ReadFile(f, &buf[0], (DWORD)buf.size(), &got, NULL) && (got == 0 || hashData(hash, &buf[0], got, 0) == 0);
		while (ok && got > 0);
	}
	unsigned char d[32];
	ok = ok && finishHash(hash, d, 32, 0) == 0;
	if (hash) destroyHash(hash);
	if (alg) closeAlg(alg, 0);
	CloseHandle(f);
	static const char kHex[] = "0123456789abcdef";
	for (int i = 0; ok && i < 32; ++i)
	{
		*hex += kHex[d[i] >> 4];
		*hex += kHex[d[i] & 15];
	}
	return ok;
}
}  // namespace detail

// vp_modinfo='s value: "-" or SHA-256s (64 hex digits each, any case) separated by commas (proxy_rt_logic.cpp IsModinfoList's
// rule, which leaves any other value out of the proxy's settings).
inline bool IsReference(const std::string& v)
{
	if (v == "-") return true;
	size_t n = 0;
	for (size_t i = 0; i <= v.size(); ++i)
	{
		const char c = i < v.size() ? v[i] : ',';
		if (c == ',')
		{
			if (n != 64) return false;
			n = 0;
		}
		else if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))
			++n;
		else
			return false;
	}
	return true;
}

// The line, without a line end. cpDir: the (1) folder (the proxy DLL's own); release and modinfo: vpproxy.ini's vp_release= and
// vp_modinfo= ("" = the key is not there; a modinfo that is no reference counts as not there).
inline std::string Line(const std::wstring& cpDir, const std::string& release, const std::string& modinfo)
{
	static const char kHead[] = "Vox Populi data: ";
	const std::string ver = release.compare(0, 8, "Release-") == 0 ? release.substr(8) : release;
	const std::string named = ver.empty() ? std::string("the Vox Populi release its DLL belongs to")
	                                      : "the Vox Populi " + ver + " release";
	if (!IsReference(modinfo))
		return std::string(kHead) + "not checked (vpproxy.ini names no Vox Populi release to compare with: an installation "
		                            "of the patch made before this check, or a layout its installer did not make)";
	if (modinfo == "-")
		return std::string(kHead) + "not checked (the patch's version table has no .modinfo hashes for " + named + ")";
	const std::string want = "," + detail::Lower(modinfo) + ",";
	// the (1) folder, then its sibling "(2) *" folders in name order
	detail::Files files;
	const size_t cut = cpDir.find_last_of(L"\\/");
	const std::wstring parent = cut == std::wstring::npos ? std::wstring() : cpDir.substr(0, cut);
	detail::ModinfoFiles(cpDir, detail::Utf8(cut == std::wstring::npos ? cpDir : cpDir.substr(cut + 1)), &files);
	if (!parent.empty())
	{
		const std::vector<std::pair<std::string, std::wstring> > dirs = detail::Names(parent, true);
		for (size_t i = 0; i < dirs.size(); ++i)
			if (dirs[i].first.compare(0, 4, "(2) ") == 0)
				detail::ModinfoFiles(parent + L"\\" + dirs[i].second, dirs[i].first, &files);
	}
	if (files.empty()) return std::string(kHead) + "not checked (no .modinfo file found beside the DLL)";
	std::vector<std::string> bad, unread;
	for (size_t i = 0; i < files.size(); ++i)
	{
		std::string h;
		if (!detail::Sha256(files[i].second, &h))
			unread.push_back(files[i].first);
		else if (want.find("," + h + ",") == std::string::npos)
			bad.push_back(files[i].first);
	}
	char n[64];
	if (!bad.empty())
	{
		_snprintf_s(n, sizeof(n), _TRUNCATE, "%u of %u", (unsigned)bad.size(), (unsigned)files.size());
		return std::string(kHead) + "development data, not a release: " + n + " .modinfo files are not those of " + named + ": " +
		       detail::Joined(bad);
	}
	if (!unread.empty()) return std::string(kHead) + "not checked (" + detail::Joined(unread) + " could not be read)";
	_snprintf_s(n, sizeof(n), _TRUNCATE, " (%u .modinfo files checked)", (unsigned)files.size());
	return std::string(kHead) + "the files of " + named + n;
}
}  // namespace VpData
