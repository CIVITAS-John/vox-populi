// report_commit_unit.cpp - ticket 5662: the commit line of the two reports (shell/common/vp_commit.h): its formatting,
// the page file setting from PagingFiles' bytes, and the registry read with stubs in place of advapi32. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Built by proxy/tests/report_commit/test_report_commit.py in the proxy's toolchain (clang-cl -m32, VC9 headers, as
// proxy_report.cpp and vp64helper.cpp) and in the server's (clang-cl -m64, /W3 /WX), and once under MSVC
// /fsanitize=address. Prints one line per case:
//   PF <name>|<PageFileText>
//   LINE <name>|<Line, without its newline>|nl=<1 when it ends in one newline>
//   READ <name>|<ReadPageFileText(stubs)>|key=<ok|other|none>|value=<ok|other|none>|closed=<n>
// and this machine's:
//   REAL total=<ullTotalPageFile MB>|avail=<ullAvailPageFile MB>|<Line(ms) without its newline>
#include "../../../shell/common/vp_commit.h"
#include <stdio.h>
#include <string.h>

namespace
{
void Pf(const char* name, const char* data, size_t bytes)
{
	printf("PF %s|%s\n", name, VpCommit::PageFileText(data, bytes).c_str());
}

// a REG_MULTI_SZ literal: the strings with their terminators and the list's own (sizeof counts the literal's last one)
#define PF(name, lit) Pf(name, lit, sizeof(lit))

void L(const char* name, unsigned long long total, unsigned long long avail, const char* pf)
{
	std::string t = VpCommit::Line(total, avail, pf);
	const bool nl = t.size() > 0 && t[t.size() - 1] == '\n' && (t.size() < 2 || t[t.size() - 2] != '\n');
	if (!t.empty() && t[t.size() - 1] == '\n') t.erase(t.size() - 1);
	printf("LINE %s|%s|nl=%d\n", name, t.c_str(), nl ? 1 : 0);
}

// the registry stubs
LONG g_openRc = ERROR_SUCCESS, g_queryRc = ERROR_SUCCESS;
DWORD g_type = REG_MULTI_SZ;
const char* g_data = "";
DWORD g_bytes = 0;
const char* g_key = "none";
const char* g_value = "none";
int g_closed = 0;
HKEY const kKey = (HKEY)(INT_PTR)0x5662;

LONG WINAPI StubOpen(HKEY root, LPCSTR sub, DWORD, REGSAM sam, PHKEY out)
{
	g_key = (root == HKEY_LOCAL_MACHINE && sub && strcmp(sub, VpCommit::MemoryManagementKey()) == 0 &&
	         (sam & KEY_QUERY_VALUE) != 0 && (sam & (KEY_SET_VALUE | KEY_CREATE_SUB_KEY)) == 0)
	            ? "ok"
	            : "other";
	if (g_openRc != ERROR_SUCCESS) return g_openRc;
	*out = kKey;
	return ERROR_SUCCESS;
}

LONG WINAPI StubQuery(HKEY k, LPCSTR name, LPDWORD, LPDWORD type, LPBYTE data, LPDWORD size)
{
	g_value = (k == kKey && name && strcmp(name, "PagingFiles") == 0) ? "ok" : "other";
	if (g_queryRc != ERROR_SUCCESS) return g_queryRc;
	if (type) *type = g_type;
	if (*size < g_bytes)
	{
		*size = g_bytes;
		return ERROR_MORE_DATA;
	}
	memcpy(data, g_data, g_bytes);
	*size = g_bytes;
	return ERROR_SUCCESS;
}

LONG WINAPI StubClose(HKEY k)
{
	if (k == kKey) ++g_closed;
	return ERROR_SUCCESS;
}

void R(const char* name, bool fns, LONG openRc, LONG queryRc, DWORD type, const char* data, DWORD bytes)
{
	g_openRc = openRc;
	g_queryRc = queryRc;
	g_type = type;
	g_data = data;
	g_bytes = bytes;
	g_key = g_value = "none";
	g_closed = 0;
	VpCommit::Reg reg;
	reg.open = fns ? StubOpen : NULL;
	reg.query = fns ? StubQuery : NULL;
	reg.close = fns ? StubClose : NULL;
	const std::string t = VpCommit::ReadPageFileText(reg);
	printf("READ %s|%s|key=%s|value=%s|closed=%d\n", name, t.c_str(), g_key, g_value, g_closed);
}
}  // namespace

int main()
{
	// the page file setting from PagingFiles' bytes
	PF("auto", "?:\\pagefile.sys\0");
	PF("auto-lower", "?:\\pagefile.sys 0 0\0");
	PF("sys-c", "C:\\pagefile.sys\0");
	PF("sys-c-00", "c:\\pagefile.sys 0 0\0");
	PF("fixed", "C:\\pagefile.sys 16384 16384\0");
	PF("range", "D:\\pagefile.sys 2048 8192\0");
	PF("two", "F:\\pagefile.sys 16384 16384\0C:\\pagefile.sys 2432 4096\0");
	PF("folder", "E:\\Some Folder\\pagefile.sys 1024 1024\0");     // a blank in the folder: no size read, no path printed
	PF("deep", "E:\\vm\\swap\\pagefile.sys 4096 4096\0");           // only the drive letter is printed
	PF("nt-prefix", "\\??\\C:\\pagefile.sys 1024 1024\0");
	PF("tabs", "  G:\\pagefile.sys\t512\t512 \0");
	PF("empty", "\0");
	Pf("zero-bytes", "", 0);
	Pf("null", NULL, 12);
	Pf("no-terminator", "C:\\pagefile.sys 300 300", 23);              // bytes not ending in a terminator
	PF("one-number", "C:\\pagefile.sys 4096\0");
	PF("three-numbers", "C:\\pagefile.sys 1 2 3\0");
	PF("letters", "C:\\pagefile.sys 4k 4k\0");
	PF("no-colon", "pagefile.sys\0");
	PF("colon-first", ":\\pagefile.sys\0");
	PF("bad-drive", "1:\\pagefile.sys 10 10\0");
	PF("auto-sized", "?:\\pagefile.sys 100 200\0");
	PF("too-big", "C:\\pagefile.sys 99999999999 99999999999\0");
	PF("many", "A:\\p 1 1\0B:\\p 2 2\0C:\\p 3 3\0D:\\p 4 4\0E:\\p 5 5\0F:\\p 6 6\0G:\\p 7 7\0H:\\p 8 8\0I:\\p 9 9\0J:\\p 10 10\0");

	// the line
	L("fork99-like", 30000ull << 20, 50ull << 20, "system managed");
	L("exact", 41234567890ull, 1234567890ull, "fixed 16384 MB on F:, 2432 to 4096 MB on C:");
	L("round-down", (1ull << 20) * 3 + 999999, 0, "none");
	L("avail-over-total", 1ull << 30, 2ull << 30, "system managed on C:");
	L("zero", 0, 0, "not readable (error 2)");

	// the registry read
	R("no-advapi32", false, ERROR_SUCCESS, ERROR_SUCCESS, REG_MULTI_SZ, "", 0);
	R("open-fails", true, ERROR_FILE_NOT_FOUND, ERROR_SUCCESS, REG_MULTI_SZ, "", 0);
	R("access-denied", true, ERROR_ACCESS_DENIED, ERROR_SUCCESS, REG_MULTI_SZ, "", 0);
	R("no-value", true, ERROR_SUCCESS, ERROR_FILE_NOT_FOUND, REG_MULTI_SZ, "", 0);
	R("dword", true, ERROR_SUCCESS, ERROR_SUCCESS, REG_DWORD, "\1\0\0\0", 4);
	R("multi", true, ERROR_SUCCESS, ERROR_SUCCESS, REG_MULTI_SZ, "C:\\pagefile.sys 8192 8192\0\0", 27);
	R("sz", true, ERROR_SUCCESS, ERROR_SUCCESS, REG_SZ, "?:\\pagefile.sys\0", 16);
	R("empty-value", true, ERROR_SUCCESS, ERROR_SUCCESS, REG_MULTI_SZ, "\0", 1);
	{
		static char big[4000];
		memset(big, 'x', sizeof(big));
		R("too-long", true, ERROR_SUCCESS, ERROR_SUCCESS, REG_MULTI_SZ, big, sizeof(big));
	}

	// this machine (what the two reports print)
	MEMORYSTATUSEX ms;
	ms.dwLength = sizeof(ms);
	if (!GlobalMemoryStatusEx(&ms))
	{
		printf("REAL GlobalMemoryStatusEx failed %lu\n", GetLastError());
		return 1;
	}
	std::string t = VpCommit::Line(ms);
	if (!t.empty() && t[t.size() - 1] == '\n') t.erase(t.size() - 1);
	printf("REAL total=%I64u|avail=%I64u|%s\n", ms.ullTotalPageFile >> 20, ms.ullAvailPageFile >> 20, t.c_str());
	return 0;
}
