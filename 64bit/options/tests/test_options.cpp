// test_options.cpp - unit tests of the options file loader (one-off 9042). Built in both trees (x86 VC9 and x64 MSVC 14)
// by options/CMakeLists.txt; run by `python ipc/build.py --test`, and under AddressSanitizer by options/test_asan.py.
//
//   test_options <docs/OPTIONS.md> <scratch folder>
//
// Every validation and error path has its negative case, checking the values AND the warnings. Files are written only
// under <scratch folder> (created, emptied of what this test wrote at the end). Nothing reads or writes the real
// Documents folder: DefaultPath is checked for its shape only. Exit 0 when every check passes, 1 otherwise, 2 on usage.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "vp64_options.h"
#include "vp64_presets.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

// Ticket 4940: the synthetic rows below leave Def's trailing valueCategory out (zero: no category per value), as the table
// does for every row but RoadLayout; clang-cl's -Wextra would call that a missing initializer.
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#endif

using namespace Vp64Opt;

namespace
{
int g_fail = 0, g_pass = 0;

void Check(bool ok, const char* name, int line)
{
	if (ok)
		++g_pass;
	else
	{
		++g_fail;
		printf("FAIL line %d: %s\n", line, name);
	}
}
#define CHECK(x) Check((x), #x, __LINE__)

// Collects warnings into one buffer, one per line.
struct Sink
{
	char text[8192];
	size_t len;
	unsigned n;
	Sink() : len(0), n(0) { text[0] = 0; }
	bool Has(const char* s) const { return strstr(text, s) != NULL; }
};
void Collect(void* ctx, const char* line)
{
	Sink* s = (Sink*)ctx;
	++s->n;
	const size_t l = strlen(line);
	if (s->len + l + 2 < sizeof(s->text))
	{
		memcpy(s->text + s->len, line, l);
		s->len += l;
		s->text[s->len++] = '\n';
		s->text[s->len] = 0;
	}
}

unsigned P(const char* text, Options& o, Sink& s) { return Parse(text, strlen(text), o, Collect, &s); }

const int kDef = -1;  // BakedTileCameraRadius default (D88)

void TestDefaults()
{
	Options o;
	CHECK(o.BakedTileCameraRadius() == kDef);
	CHECK(o.fromFile[kBakedTileCameraRadius] == 0);
	CHECK(Definition(kBakedTileCameraRadius).defaultValue == -1);
	CHECK(Definition(kBakedTileCameraRadius).minValue == -1);
	CHECK(Definition(kBakedTileCameraRadius).maxValue == 128);
	CHECK(strcmp(Definition(kBakedTileCameraRadius).section, "Renderer") == 0);
	CHECK(FindKey("bakedtilecameraradius", 21) == kBakedTileCameraRadius);
	CHECK(FindKey("BakedTileCameraRadiu", 20) == kCount);
	CHECK(FindKey("", 0) == kCount);
	Sink s;
	CHECK(P("", o, s) == 0 && o.BakedTileCameraRadius() == kDef && s.n == 0);
	CHECK(Parse(NULL, 5, o, Collect, &s) == 0 && o.BakedTileCameraRadius() == kDef);
}

void TestValid()
{
	Options o;
	Sink s;
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 5\n", o, s) == 0 && o.BakedTileCameraRadius() == 5 &&
	      o.fromFile[kBakedTileCameraRadius] == 1);
	Sink s2;  // case, spacing, tabs, CRLF, no final newline, BOM
	CHECK(P("\xEF\xBB\xBF  [ renderer ]  \r\n\tbakedTILEcameraRADIUS\t=\t-1\t", o, s2) == 0 &&
	      o.BakedTileCameraRadius() == -1 && o.fromFile[0] == 1);
	Sink s3;  // CR-only line ends, comments of both kinds, blank lines
	CHECK(P("; c\r# c\r\r[Renderer]\rBakedTileCameraRadius=128\r", o, s3) == 0 && o.BakedTileCameraRadius() == 128);
	Sink s4;  // inline comments, quotes, sign, leading zeros
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 7 ; less memory\n", o, s4) == 0 && o.BakedTileCameraRadius() == 7);
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 7\t# x\n", o, s4) == 0 && o.BakedTileCameraRadius() == 7);
	CHECK(P("[Renderer]\nBakedTileCameraRadius = \"12\"\n", o, s4) == 0 && o.BakedTileCameraRadius() == 12);
	CHECK(P("[Renderer]\nBakedTileCameraRadius = +0\n", o, s4) == 0 && o.BakedTileCameraRadius() == 0);
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 0005\n", o, s4) == 0 && o.BakedTileCameraRadius() == 5);
	CHECK(s4.n == 0);
	// a parse starts from the defaults: an earlier parse's value does not leak
	CHECK(P("", o, s4) == 0 && o.BakedTileCameraRadius() == kDef && o.fromFile[0] == 0);
}

void TestBadValues()
{
	const char* bad[] = {"abc", "5.0", "0x10", "-2", "129", "999999999", "9999999999", "-", "+", "5 5", "1e3", "\"\"",
	                     "five", "--1", "5abc"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nBakedTileCameraRadius = %s\n", bad[i]);
		Options o;
		Sink s;
		const unsigned n = P(text, o, s);
		const bool ok = n == 1 && s.n == 1 && o.BakedTileCameraRadius() == kDef && o.fromFile[0] == 0;
		if (!ok) printf("  bad value '%s': %u warnings, value %d: %s", bad[i], n, o.BakedTileCameraRadius(), s.text);
		CHECK(ok);
	}
	Options o;
	Sink s;
	CHECK(P("[Renderer]\nBakedTileCameraRadius = abc\n", o, s) == 1);
	CHECK(s.Has("line 2: BakedTileCameraRadius = abc: not a whole number from -1 to 128; the default -1 is used"));
	Sink s2;  // empty value, and a value that is only a comment
	CHECK(P("[Renderer]\nBakedTileCameraRadius =\n", o, s2) == 1 && o.BakedTileCameraRadius() == kDef);
	CHECK(s2.Has("line 2: BakedTileCameraRadius has no value; the default -1 is used"));
	Sink s3;
	CHECK(P("[Renderer]\nBakedTileCameraRadius = ; nothing\n", o, s3) == 1 && o.BakedTileCameraRadius() == kDef);
	// a valid value followed by an invalid one: the last line decides, and it says "default"
	Sink s4;
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 5\nBakedTileCameraRadius = x\n", o, s4) == 2 &&
	      o.BakedTileCameraRadius() == kDef && o.fromFile[0] == 0);
	CHECK(s4.Has("line 3: BakedTileCameraRadius is set again (first on line 2); the last one counts"));
	// a ';' inside a value without a space before it is part of the value (and so invalid here)
	Sink s5;
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 5;x\n", o, s5) == 1 && o.BakedTileCameraRadius() == kDef);
	// a long bad value is cut in the warning
	Sink s6;
	char text[600];
	strcpy_s(text, "[Renderer]\nBakedTileCameraRadius = ");
	for (int i = 0; i < 300; ++i) strcat_s(text, "z");
	CHECK(P(text, o, s6) == 1 && o.BakedTileCameraRadius() == kDef && s6.len < 300);
}

void TestStructure()
{
	Options o;
	Sink s;  // unknown key: ignored, other keys still read
	CHECK(P("[Renderer]\nFoo = 3\nBakedTileCameraRadius = 4\n", o, s) == 1 && o.BakedTileCameraRadius() == 4);
	CHECK(s.Has("line 2: unknown option 'Foo' (ignored)"));
	Sink s2;  // unknown section: warned, its known keys honoured with a second warning
	CHECK(P("[Graphics]\nBakedTileCameraRadius = 3\n", o, s2) == 2 && o.BakedTileCameraRadius() == 3);
	CHECK(s2.Has("line 1: [Graphics]: no option belongs to this section; its keys are still read"));
	CHECK(s2.Has("line 2: BakedTileCameraRadius belongs in [Renderer], not [Graphics]; it is read anyway"));
	Sink s3;  // before any section
	CHECK(P("BakedTileCameraRadius = 2\n", o, s3) == 1 && o.BakedTileCameraRadius() == 2);
	CHECK(s3.Has("line 1: BakedTileCameraRadius comes before any section; it belongs in [Renderer] and is read anyway"));
	Sink s4;  // duplicate valid: last wins
	CHECK(P("[Renderer]\nBakedTileCameraRadius = 2\nBakedTileCameraRadius = 9\n", o, s4) == 1 &&
	      o.BakedTileCameraRadius() == 9);
	Sink s5;  // garbage lines
	CHECK(P("[Renderer\nhello\n= 5\n[Renderer]\nBakedTileCameraRadius = 6\n", o, s5) == 3 &&
	      o.BakedTileCameraRadius() == 6);
	CHECK(s5.Has("line 1: '[Renderer': a section header must end with ']' (ignored)"));
	CHECK(s5.Has("line 2: 'hello': not a comment, a [section] or key = value (ignored)"));
	CHECK(s5.Has("line 3: '= 5': no key before '=' (ignored)"));
	Sink s6;  // an empty section header
	CHECK(P("[]\n", o, s6) == 1);
	Sink s7;  // a NUL byte in a line: no crash, the line is not a known key
	const char nul[] = "[Renderer]\nBaked\0TileCameraRadius = 3\n";
	CHECK(Parse(nul, sizeof(nul) - 1, o, Collect, &s7) == 1 && o.BakedTileCameraRadius() == kDef);
	// NULL callback: still counted
	CHECK(Parse("x\ny\n", 4, o, NULL, NULL) == 2);
	// a very long section name is cut, not overflowed
	Sink s8;
	char text[400] = "[";
	for (int i = 0; i < 200; ++i) strcat_s(text, "S");
	strcat_s(text, "]\nBakedTileCameraRadius = 1\n");
	CHECK(P(text, o, s8) == 2 && o.BakedTileCameraRadius() == 1);
}

void TestDefaultText()
{
	const size_t n = DefaultFileText(NULL, 0);
	// < 60000 (under kMaxFileBytes, 64 KB, so that the proxy reads its own default file): was < 30000 until ticket 5487's
	// player-effect lines took the text past 32 KB (about 35 KB), < 8000 until ticket 4931's [Extras] block (each later
	// extra adds about 0.4 KB), < 4000 until ticket 4853's ServerFarmFields took the text past 4 KB. Every buffer of the
	// default text in this file is 65536 (32768 until 5487; 0185/4853: a full buffer ended the process in strcpy_s).
	CHECK(n > 200 && n < 60000 && n < (size_t)kMaxFileBytes);
	printf("  default file text: %u bytes\n", (unsigned)n);
	static char buf[65536];   // the default file text of every option (it grows with each option)
	CHECK(DefaultFileText(buf, sizeof(buf)) == n && strlen(buf) == n);
	// round trip: the default file parses with no warning and gives the defaults (the option lines are commented out)
	Options o;
	Sink s;
	CHECK(Parse(buf, n, o, Collect, &s) == 0 && o.BakedTileCameraRadius() == kDef && o.fromFile[0] == 0);
	CHECK(strstr(buf, "[Renderer]\r\n") != NULL);
	CHECK(strstr(buf, "\r\n; BakedTileCameraRadius = -1\r\n") != NULL);
	// uncommenting the option line gives a file that sets it, with no warning
	static char edited[65536];   // 8192 until ticket 4931; 4096 until ticket 4853 (the default text passed 4 KB: strcpy_s
	                             // ended the process)
	strcpy_s(edited, buf);
	char* p = strstr(edited, "; BakedTileCameraRadius = -1");
	CHECK(p != NULL);
	if (p)
	{
		memmove(p, p + 2, strlen(p + 2) + 1);
		p[strlen("BakedTileCameraRadius = ")] = '5';
		p[strlen("BakedTileCameraRadius = ") + 1] = ' ';
		Sink s2;
		CHECK(Parse(edited, strlen(edited), o, Collect, &s2) == 0 && o.BakedTileCameraRadius() == 5);
	}
	// plain ASCII, CRLF only, no line over 100 characters
	bool ascii = true, crlf = true, shortLines = true;
	size_t lineStart = 0;
	for (size_t i = 0; i < n; ++i)
	{
		if ((unsigned char)buf[i] > 126 || ((unsigned char)buf[i] < 32 && buf[i] != '\r' && buf[i] != '\n')) ascii = false;
		if (buf[i] == '\n' && (i == 0 || buf[i - 1] != '\r')) crlf = false;
		if (buf[i] == '\n')
		{
			if (i - lineStart > 100) shortLines = false;
			lineStart = i + 1;
		}
	}
	CHECK(ascii);
	CHECK(crlf);
	CHECK(shortLines);
	// truncation: snprintf semantics
	char small[10];
	CHECK(DefaultFileText(small, sizeof(small)) == n && strlen(small) == 9);
	char one[1] = {'x'};
	CHECK(DefaultFileText(one, 1) == n && one[0] == 0);
}

// ---------------------------------------------------------------------------------------------------- files
wchar_t g_scratch[MAX_PATH];

void PathIn(wchar_t* out, const wchar_t* name)
{
	_snwprintf_s(out, MAX_PATH, _TRUNCATE, L"%s\\%s", g_scratch, name);
}

bool WriteBytes(const wchar_t* path, const void* data, DWORD n)
{
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	DWORD put = 0;
	const bool ok = WriteFile(h, data, n, &put, NULL) && put == n;
	CloseHandle(h);
	return ok;
}

DWORD ReadBytes(const wchar_t* path, char* buf, DWORD cap)
{
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return 0;
	DWORD got = 0;
	ReadFile(h, buf, cap, &got, NULL);
	CloseHandle(h);
	return got;
}

void TestFiles()
{
	wchar_t path[MAX_PATH];
	Options o;
	unsigned nw = 99;
	// missing: defaults, no warning
	PathIn(path, L"missing.ini");
	DeleteFileW(path);
	Sink s;
	o.value[0] = 77;
	CHECK(LoadFile(path, o, Collect, &s, &nw) == kMissing && nw == 0 && s.n == 0 && o.BakedTileCameraRadius() == kDef);
	wchar_t deep[MAX_PATH];
	PathIn(deep, L"no-such-folder\\VP64Options.ini");
	CHECK(LoadFile(deep, o, Collect, &s, NULL) == kMissing);
	// create: written once, then never overwritten
	PathIn(path, L"VP64Options.ini");
	DeleteFileW(path);
	unsigned long err = 1;
	CHECK(CreateDefaultFile(path, &err) == kCreated && err == 0);
	static char a[65536], b[65536];   // 8192 until ticket 4931's [Extras] block
	const DWORD an = ReadBytes(path, a, sizeof(a));
	CHECK(an == DefaultFileText(NULL, 0) && an > 0);
	b[0] = 0;
	DefaultFileText(b, sizeof(b));
	CHECK(memcmp(a, b, an) == 0);
	Sink s2;
	CHECK(LoadFile(path, o, Collect, &s2, &nw) == kLoaded && nw == 0 && o.BakedTileCameraRadius() == kDef);
	const char mine[] = "[Renderer]\r\nBakedTileCameraRadius = 5\r\n";
	CHECK(WriteBytes(path, mine, sizeof(mine) - 1));
	CHECK(CreateDefaultFile(path, &err) == kExists);
	CHECK(ReadBytes(path, a, sizeof(a)) == sizeof(mine) - 1 && memcmp(a, mine, sizeof(mine) - 1) == 0);
	CHECK(LoadFile(path, o, Collect, &s2, &nw) == kLoaded && nw == 0 && o.BakedTileCameraRadius() == 5 &&
	      o.fromFile[0] == 1);
	// create into a missing folder: fails, error code reported, nothing created
	err = 0;
	CHECK(CreateDefaultFile(deep, &err) == kCreateFailed && err == ERROR_PATH_NOT_FOUND);
	CHECK(GetFileAttributesW(deep) == INVALID_FILE_ATTRIBUTES);
	// warnings counted through LoadFile
	const char bad[] = "[Renderer]\nBakedTileCameraRadius = big\nX = 1\n";
	CHECK(WriteBytes(path, bad, sizeof(bad) - 1));
	Sink s3;
	CHECK(LoadFile(path, o, Collect, &s3, &nw) == kLoaded && nw == 2 && s3.n == 2 && o.BakedTileCameraRadius() == kDef);
	// UTF-16LE with BOM (Notepad "Unicode")
	const wchar_t wide[] = L"\xFEFF[Renderer]\r\nBakedTileCameraRadius = 3\r\n";
	CHECK(WriteBytes(path, wide, (DWORD)(wcslen(wide) * sizeof(wchar_t))));
	Sink s4;
	CHECK(LoadFile(path, o, Collect, &s4, &nw) == kLoaded && nw == 0 && o.BakedTileCameraRadius() == 3);
	// UTF-16LE BOM only (empty)
	CHECK(WriteBytes(path, "\xFF\xFE", 2));
	CHECK(LoadFile(path, o, Collect, &s4, &nw) == kLoaded && nw == 0 && o.BakedTileCameraRadius() == kDef);
	// UTF-16BE: refused, defaults, one warning
	const char be[] = "\xFE\xFF\0[\0R";
	CHECK(WriteBytes(path, be, sizeof(be) - 1));
	Sink s5;
	CHECK(LoadFile(path, o, Collect, &s5, &nw) == kUnreadable && nw == 1 && o.BakedTileCameraRadius() == kDef);
	CHECK(s5.Has("UTF-16 big-endian"));
	// too large: not read, defaults, one warning (a valid setting at the start must NOT be taken)
	static char big[kMaxFileBytes + 2];
	memset(big, ';', sizeof(big));
	memcpy(big, mine, sizeof(mine) - 1);
	big[sizeof(mine) - 1] = '\n';
	CHECK(WriteBytes(path, big, sizeof(big)));
	Sink s6;
	CHECK(LoadFile(path, o, Collect, &s6, &nw) == kTooLarge && nw == 1 && o.BakedTileCameraRadius() == kDef);
	// exactly the limit: read
	CHECK(WriteBytes(path, big, kMaxFileBytes));
	Sink s7;
	CHECK(LoadFile(path, o, Collect, &s7, &nw) == kLoaded && o.BakedTileCameraRadius() == 5);
	// empty file
	CHECK(WriteBytes(path, "", 0));
	CHECK(LoadFile(path, o, Collect, &s7, &nw) == kLoaded && nw == 0 && o.BakedTileCameraRadius() == kDef);
	// locked against reading (opened without sharing): unreadable, defaults, one warning
	CHECK(WriteBytes(path, mine, sizeof(mine) - 1));
	HANDLE lock = CreateFileW(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	CHECK(lock != INVALID_HANDLE_VALUE);
	Sink s8;
	CHECK(LoadFile(path, o, Collect, &s8, &nw) == kUnreadable && nw == 1 && o.BakedTileCameraRadius() == kDef);
	CHECK(s8.Has("cannot open the file: error 32"));
	if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
	// a folder in place of the file: unreadable
	wchar_t dir[MAX_PATH];
	PathIn(dir, L"a-folder.ini");
	CreateDirectoryW(dir, NULL);
	Sink s9;
	CHECK(LoadFile(dir, o, Collect, &s9, &nw) == kUnreadable && nw == 1);
	CHECK(CreateDefaultFile(dir, &err) != kCreated);
	RemoveDirectoryW(dir);
	// a non-ASCII path
	PathIn(path, L"\x0410\x0440\x0442 options.ini");
	DeleteFileW(path);
	CHECK(CreateDefaultFile(path, &err) == kCreated);
	CHECK(LoadFile(path, o, Collect, &s9, &nw) == kLoaded && nw == 0);
	char u8[MAX_PATH * 3];
	wchar_t back[MAX_PATH];
	CHECK(WideToUtf8(path, u8, sizeof(u8)) && Utf8ToWide(u8, back, MAX_PATH) && wcscmp(back, path) == 0);
	DeleteFileW(path);
	PathIn(path, L"VP64Options.ini");
	DeleteFileW(path);
}

void TestConversions()
{
	char u8[8];
	CHECK(WideToUtf8(L"abc", u8, sizeof(u8)) && strcmp(u8, "abc") == 0);
	CHECK(!WideToUtf8(L"abcdefghij", u8, sizeof(u8)) && u8[0] == 0);  // too small
	CHECK(!WideToUtf8(NULL, u8, sizeof(u8)) && !WideToUtf8(L"a", NULL, 4) && !WideToUtf8(L"a", u8, 0));
	wchar_t w[8];
	CHECK(Utf8ToWide("\xD0\x90", w, 8) && w[0] == 0x0410 && w[1] == 0);
	CHECK(!Utf8ToWide("\xC0\xC0", w, 8) && w[0] == 0);  // invalid UTF-8
	CHECK(!Utf8ToWide("abcdefghij", w, 8) && w[0] == 0);
}

void TestDefaultPath()
{
	wchar_t buf[1024];
	wchar_t saved[1024];
	const DWORD had = GetEnvironmentVariableW(VP64OPT_ENV_VAR, saved, 1024);
	// the environment variable wins
	SetEnvironmentVariableW(VP64OPT_ENV_VAR, L"X:\\somewhere\\opts.ini");
	CHECK(DefaultPath(buf, 1024) == kPathEnv && wcscmp(buf, L"X:\\somewhere\\opts.ini") == 0);
	// set but longer than the buffer: refused, not silently replaced by Documents
	wchar_t tiny[8];
	CHECK(DefaultPath(tiny, 8) == kPathNone && tiny[0] == 0);
	// empty: Documents (shape only; nothing is created or read there)
	SetEnvironmentVariableW(VP64OPT_ENV_VAR, L"");
	CHECK(DefaultPath(buf, 1024) == kPathDocuments);
	const wchar_t* tail = L"\\My Games\\Sid Meier's Civilization 5\\VP64Options.ini";
	const size_t bl = wcslen(buf), tl = wcslen(tail);
	CHECK(bl > tl && wcscmp(buf + bl - tl, tail) == 0);
	SetEnvironmentVariableW(VP64OPT_ENV_VAR, NULL);
	CHECK(DefaultPath(buf, 1024) == kPathDocuments);
	CHECK(DefaultPath(buf, 10) == kPathNone);  // buffer too small for the Documents path
	CHECK(DefaultPath(NULL, 10) == kPathNone && DefaultPath(buf, 0) == kPathNone);
	if (had && had < 1024) SetEnvironmentVariableW(VP64OPT_ENV_VAR, saved);
}

// Issue 3305: [Renderer] ServerRenderer, 0 (default) or 1; everything else gives the default with one warning.
void TestServerRenderer()
{
	Options o;
	CHECK(o.ServerRenderer() == 0 && o.fromFile[kServerRenderer] == 0);
	CHECK(Definition(kServerRenderer).defaultValue == 0 && Definition(kServerRenderer).minValue == 0 &&
	      Definition(kServerRenderer).maxValue == 1);
	CHECK(strcmp(Definition(kServerRenderer).section, "Renderer") == 0);
	CHECK(FindKey("serverrenderer", 14) == kServerRenderer && FindKey("ServerRendere", 13) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s) == 0 && o.ServerRenderer() == 1 &&
	      o.fromFile[kServerRenderer] == 1 && o.BakedTileCameraRadius() == kDef && o.fromFile[kBakedTileCameraRadius] == 0);
	Sink s2;
	CHECK(P("[Renderer]\nServerRenderer = 0\nBakedTileCameraRadius = 5\n", o, s2) == 0 && o.ServerRenderer() == 0 &&
	      o.fromFile[kServerRenderer] == 1 && o.BakedTileCameraRadius() == 5);
	const char* bad[] = {"2", "-1", "on", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerRenderer = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerRenderer() == 0 && o.fromFile[kServerRenderer] == 0;
		if (!ok) printf("  ServerRenderer bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerRenderer(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerRenderer = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerRenderer = 2: not a whole number from 0 to 1; the default 0 is used"));
	// the default file lists it commented out at 0 and parses back to the defaults
	static char buf[65536];   // the default file text of every option (it grows with each option)
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerRenderer = 0\r\n") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerRenderer() == 0 && o.fromFile[kServerRenderer] == 0);
}

// Issue 0172: [Renderer] WhiteFogMask, 0 or 1; everything else gives the default with one warning. The default is 1
// (on) since D136 (issue 0185); 0 still turns it off.
void TestWhiteFogMask()
{
	Options o;
	CHECK(o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0);
	CHECK(Definition(kWhiteFogMask).defaultValue == 1 && Definition(kWhiteFogMask).minValue == 0 &&
	      Definition(kWhiteFogMask).maxValue == 1);
	CHECK(strcmp(Definition(kWhiteFogMask).section, "Renderer") == 0);
	CHECK(FindKey("whitefogmask", 12) == kWhiteFogMask && FindKey("WhiteFogMas", 11) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nWhiteFogMask = 0\n", o, s) == 0 && o.WhiteFogMask() == 0 && o.fromFile[kWhiteFogMask] == 1 &&
	      o.ServerRenderer() == 0 && o.fromFile[kServerRenderer] == 0);
	Sink s1;
	CHECK(P("[Renderer]\nWhiteFogMask = 1\n", o, s1) == 0 && o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 1);
	Sink s2;
	CHECK(P("[Renderer]\nServerRenderer = 1\nWhiteFogMask = 0\n", o, s2) == 0 && o.WhiteFogMask() == 0 &&
	      o.fromFile[kWhiteFogMask] == 1 && o.ServerRenderer() == 1);
	// a file without the key, or with only another key, keeps it on
	Sink s5;
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s5) == 0 && o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0);
	Sink s6;
	CHECK(P("", o, s6) == 0 && o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nWhiteFogMask = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0;
		if (!ok) printf("  WhiteFogMask bad value '%s': %u warnings, value %d: %s", bad[i], n, o.WhiteFogMask(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nWhiteFogMask = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: WhiteFogMask = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];   // the default file text of every option (it grows with each option)
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; WhiteFogMask = 1\r\n") != NULL && strstr(buf, "1 = on (default)") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0);
}

// Ticket 0487 made [Renderer] UiDrawListGrowth (id 3, default 1); the owner, in person, one-off 9081, 2026-11-22, removed it
// as an option (the proxy always grows the UI draw buffers): id 3 is a reserved row, and a player's line for the old key
// is an unknown option (one warning, ignored).
void TestUiDrawListGrowth()
{
	const Def& d = Definition(kReserved3);
	CHECK(d.key[0] == 0 && d.title == NULL && d.category == kCatNone && d.needsKey == NULL &&
	      strcmp(d.section, "Renderer") == 0);
	CHECK(FindKey("uidrawlistgrowth", 16) == kCount && FindKey("UiDrawListGrowth", 16) == kCount);
	Options o;
	Sink s;
	CHECK(P("[Renderer]\nUiDrawListGrowth = 0\nWhiteFogMask = 0\n", o, s) == 1 && o.WhiteFogMask() == 0);
	CHECK(s.Has("line 2: unknown option 'UiDrawListGrowth' (ignored)"));
	for (int i = 0; i < kCount; ++i) CHECK(o.value[i] == Definition((Id)i).defaultValue || i == kWhiteFogMask);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "UiDrawListGrowth") == NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0);
}

// Issue 4759: [Renderer] ServerUnits, 1 (default since ticket 4781, D352; was 0, epic 0040's O1 (a), until 2026-12-02) or
// 0; everything else gives the default with one warning.
void TestServerUnits()
{
	Options o;
	CHECK(o.ServerUnits() == 1 && o.fromFile[kServerUnits] == 0);
	CHECK(Definition(kServerUnits).defaultValue == 1 && Definition(kServerUnits).minValue == 0 &&
	      Definition(kServerUnits).maxValue == 1);
	CHECK(strcmp(Definition(kServerUnits).section, "Renderer") == 0);
	CHECK(FindKey("serverunits", 11) == kServerUnits && FindKey("ServerUnit", 10) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerUnits = 1\n", o, s) == 0 && o.ServerUnits() == 1 && o.fromFile[kServerUnits] == 1 &&
	      o.ServerRenderer() == 0 && o.fromFile[kServerRenderer] == 0);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerUnits = 0\n", o, s1) == 0 && o.ServerUnits() == 0 &&
	      o.fromFile[kServerUnits] == 1 && o.ServerRenderer() == 1);
	Sink s2;  // a file without the key keeps the default (ticket 4781: the server draws the units)
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s2) == 0 && o.ServerUnits() == 1 && o.fromFile[kServerUnits] == 0);
	Sink s2b;  // 0 alone, from the file
	CHECK(P("[Renderer]\nServerUnits = 0\n", o, s2b) == 0 && o.ServerUnits() == 0 && o.fromFile[kServerUnits] == 1 &&
	      o.ServerRenderer() == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerUnits = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerUnits() == 1 && o.fromFile[kServerUnits] == 0;
		if (!ok) printf("  ServerUnits bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerUnits(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerUnits = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerUnits = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];   // the default file text of every option (it grows with each option)
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerUnits = 1\r\n") != NULL &&
	      strstr(buf, "\r\n; ServerUnits = 0\r\n") == NULL &&
	      strstr(buf, "1 = on (default): the server draws the units, and with ServerCombat = 1") != NULL &&
	      strstr(buf, "0 = off: the game draws the units itself.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerUnits() == 1 && o.fromFile[kServerUnits] == 0);
}

// Ticket 0199 part 2: [Renderer] ServerArc, 0 (default until the live checks pass) or 1; everything else gives the
// default with one warning.
void TestServerArc()
{
	Options o;
	CHECK(o.ServerArc() == 0 && o.fromFile[kServerArc] == 0);
	CHECK(Definition(kServerArc).defaultValue == 0 && Definition(kServerArc).minValue == 0 &&
	      Definition(kServerArc).maxValue == 1);
	CHECK(strcmp(Definition(kServerArc).section, "Renderer") == 0);
	CHECK(FindKey("serverarc", 9) == kServerArc && FindKey("ServerArcs", 10) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerArc = 1\n", o, s) == 0 && o.ServerArc() == 1 && o.fromFile[kServerArc] == 1 &&
	      o.ServerRenderer() == 0 && o.ServerUnits() == 1);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerArc = 0\n", o, s1) == 0 && o.ServerArc() == 0 &&
	      o.fromFile[kServerArc] == 1 && o.ServerRenderer() == 1);
	Sink s2;  // a file without the key keeps the default
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s2) == 0 && o.ServerArc() == 0 && o.fromFile[kServerArc] == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerArc = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerArc() == 0 && o.fromFile[kServerArc] == 0;
		if (!ok) printf("  ServerArc bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerArc(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerArc = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerArc = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerArc = 0\r\n") != NULL &&
	      strstr(buf, "0 = off (default): the game draws the arc itself.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerArc() == 0 && o.fromFile[kServerArc] == 0);
}

// Ticket 0300 part 2: [Renderer] ServerPath, 0 (default until the live checks pass) or 1; everything else gives the
// default with one warning; it is independent of ServerArc.
void TestServerPath()
{
	Options o;
	CHECK(o.ServerPath() == 0 && o.fromFile[kServerPath] == 0);
	CHECK(Definition(kServerPath).defaultValue == 0 && Definition(kServerPath).minValue == 0 &&
	      Definition(kServerPath).maxValue == 1);
	CHECK(strcmp(Definition(kServerPath).section, "Renderer") == 0);
	CHECK(FindKey("serverpath", 10) == kServerPath && FindKey("ServerPaths", 11) == kCount &&
	      FindKey("ServerPat", 9) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerPath = 1\n", o, s) == 0 && o.ServerPath() == 1 && o.fromFile[kServerPath] == 1 &&
	      o.ServerRenderer() == 0 && o.ServerArc() == 0 && o.ServerUnits() == 1);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerArc = 1\nServerPath = 0\n", o, s1) == 0 && o.ServerPath() == 0 &&
	      o.fromFile[kServerPath] == 1 && o.ServerArc() == 1 && o.ServerRenderer() == 1);
	Sink s2;  // a file without the key keeps the default
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s2) == 0 && o.ServerPath() == 0 && o.fromFile[kServerPath] == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", "", "0x1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerPath = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerPath() == 0 && o.fromFile[kServerPath] == 0;
		if (!ok) printf("  ServerPath bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerPath(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerPath = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerPath = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerPath = 0\r\n") != NULL &&
	      strstr(buf, "0 = off (default): the game draws the markers itself.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerPath() == 0 && o.fromFile[kServerPath] == 0);
}

// Ticket 4853 (epic 0528 D): [Renderer] ServerFarmFields, 0 (default) or 1; everything else gives the default with one
// warning; independent of the other server options.
void TestServerFarmFields()
{
	Options o;
	CHECK(o.ServerFarmFields() == 0 && o.fromFile[kServerFarmFields] == 0);
	CHECK(Definition(kServerFarmFields).defaultValue == 0 && Definition(kServerFarmFields).minValue == 0 &&
	      Definition(kServerFarmFields).maxValue == 1);
	CHECK(strcmp(Definition(kServerFarmFields).section, "Renderer") == 0);
	CHECK(FindKey("serverfarmfields", 16) == kServerFarmFields && FindKey("ServerFarmField", 15) == kCount &&
	      FindKey("ServerFarmFieldss", 17) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerFarmFields = 1\n", o, s) == 0 && o.ServerFarmFields() == 1 &&
	      o.fromFile[kServerFarmFields] == 1 && o.ServerRenderer() == 0 && o.ServerPath() == 0 && o.ServerArc() == 0);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerPath = 1\nServerFarmFields = 0\n", o, s1) == 0 &&
	      o.ServerFarmFields() == 0 && o.fromFile[kServerFarmFields] == 1 && o.ServerPath() == 1 && o.ServerRenderer() == 1);
	Sink s2;  // a file without the key keeps the default
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s2) == 0 && o.ServerFarmFields() == 0 && o.fromFile[kServerFarmFields] == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", "", "0x1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerFarmFields = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerFarmFields() == 0 && o.fromFile[kServerFarmFields] == 0;
		if (!ok) printf("  ServerFarmFields bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerFarmFields(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerFarmFields = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerFarmFields = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerFarmFields = 0\r\n") != NULL &&
	      strstr(buf, "0 = off (default): the game lays out the farm fields itself.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerFarmFields() == 0 && o.fromFile[kServerFarmFields] == 0);
}

// Ticket 5203 (epic 0377, D255): [Renderer] ServerMinimap, id 51, 0 (default) or 1; everything else gives the default
// with one warning; not an extra; in the default file under [Renderer]; independent of the other server options.
void TestServerMinimap()
{
	Options o;
	CHECK(kServerMinimap == 51 && kAirAnimationMaxSeconds == 50 && kCount == 76);
	CHECK(o.ServerMinimap() == 0 && o.Get(kServerMinimap) == 0 && o.fromFile[kServerMinimap] == 0);
	const Def& d = Definition(kServerMinimap);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.type == kTypeInt && strcmp(d.section, "Renderer") == 0 &&
	      strcmp(d.key, "ServerMinimap") == 0);
	CHECK(FindKey("serverminimap", 13) == kServerMinimap && FindKey("SERVERMINIMAP", 13) == kServerMinimap &&
	      FindKey("ServerMinima", 12) == kCount && FindKey("ServerMinimapp", 14) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nServerMinimap = 1\n", o, s) == 0 && o.ServerMinimap() == 1 && o.fromFile[kServerMinimap] == 1 &&
	      o.ServerRenderer() == 0 && o.ServerFarmFields() == 0 && o.ServerPath() == 0);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerMinimap = 0\n", o, s1) == 0 && o.ServerMinimap() == 0 &&
	      o.fromFile[kServerMinimap] == 1 && o.ServerRenderer() == 1);
	const char* bad[] = {"2", "-1", "on", "", "0x1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerMinimap = %s\n", bad[i]);
		Sink sb;
		CHECK(P(text, o, sb) == 1 && o.ServerMinimap() == 0 && o.fromFile[kServerMinimap] == 0);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerMinimap = 2\n", o, s3) == 1);
	CHECK(s3.Has("ServerMinimap = 2: not a whole number from 0 to 1; the default 0 is used"));
	char buf2[200];
	DescribeExtra(o, kServerMinimap, buf2, sizeof(buf2));
	CHECK(strcmp(buf2, "option 51: not an extra") == 0 || strstr(buf2, "not an extra") != NULL);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n; ServerMinimap = 0\r\n") != NULL &&
	      strstr(buf, "0 = off (default): the game draws the minimap itself.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerMinimap() == 0 && o.fromFile[kServerMinimap] == 0);
}

// Ticket 5701 (follows 5677, VP64 fork issue #102, D255): [Renderer] TerrainFactor2Grid, id 68, 0 (default) or 1;
// everything else gives the default with one warning; not an extra; group A, picture only; in the default file under
// [Renderer], after ServerMinimap; independent of the other server options.
void TestTerrainFactor2Grid()
{
	Options o;
	CHECK(kTerrainFactor2Grid == 68 && kFixMusicKeptSound == 67 && kCount == 76);
	CHECK(o.TerrainFactor2Grid() == 0 && o.Get(kTerrainFactor2Grid) == 0 && o.fromFile[kTerrainFactor2Grid] == 0);
	const Def& d = Definition(kTerrainFactor2Grid);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.type == kTypeInt && strcmp(d.section, "Renderer") == 0 &&
	      strcmp(d.key, "TerrainFactor2Grid") == 0 && d.category == kCatNone && d.needsKey == NULL && d.testOnly == 0);
	CHECK(d.title != NULL && strcmp(d.title, "Terrain without tessellation stages") == 0);
	CHECK(d.live == kLiveAtOnce && d.multiplayer == kMpPictureOnly);
	CHECK(FindKey("terrainfactor2grid", 18) == kTerrainFactor2Grid && FindKey("TERRAINFACTOR2GRID", 18) == kTerrainFactor2Grid &&
	      FindKey("TerrainFactor2Gri", 17) == kCount && FindKey("TerrainFactor2Grids", 19) == kCount);
	Sink s;
	CHECK(P("[Renderer]\nTerrainFactor2Grid = 1\n", o, s) == 0 && o.TerrainFactor2Grid() == 1 &&
	      o.fromFile[kTerrainFactor2Grid] == 1 && o.ServerRenderer() == 0 && o.ServerMinimap() == 0 && o.ServerUnits() == 1);
	Sink s1;
	CHECK(P("[Renderer]\nServerRenderer = 1\nTerrainFactor2Grid = 0\n", o, s1) == 0 && o.TerrainFactor2Grid() == 0 &&
	      o.fromFile[kTerrainFactor2Grid] == 1 && o.ServerRenderer() == 1);
	const char* bad[] = {"2", "-1", "on", "", "0x1", "1.0"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nTerrainFactor2Grid = %s\n", bad[i]);
		Sink sb;
		CHECK(P(text, o, sb) == 1 && o.TerrainFactor2Grid() == 0 && o.fromFile[kTerrainFactor2Grid] == 0);
	}
	Sink s3;
	CHECK(P("[Renderer]\nTerrainFactor2Grid = 2\n", o, s3) == 1);
	CHECK(s3.Has("TerrainFactor2Grid = 2: not a whole number from 0 to 1; the default 0 is used"));
	char buf2[200];
	DescribeExtra(o, kTerrainFactor2Grid, buf2, sizeof(buf2));
	CHECK(strstr(buf2, "not an extra") != NULL);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* row = strstr(buf, "\r\n; TerrainFactor2Grid = 0\r\n");
	const char* minimap = strstr(buf, "\r\n; ServerMinimap = 0\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && row != NULL && minimap != NULL && extras != NULL && minimap < row && row < extras &&
	      strstr(buf, "  0 = off (default): the tessellation stages, as the game.") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.TerrainFactor2Grid() == 0 && o.fromFile[kTerrainFactor2Grid] == 0);
}

// Ticket 4662 (D165 option 3): [Performance] AiUpdateTickMs, -1 (stock) or 0..100; everything else gives the default
// with one warning. Ticket 0566 (D191): the default is 0 (was -1); an explicit -1 still gives the stock pacing.
// AiSkipVisualDrain (option 2, ticket 4665) is its own key (TestAiSkipVisualDrain).
void TestAiUpdateTickMs()
{
	Options o;
	CHECK(o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
	CHECK(Definition(kAiUpdateTickMs).defaultValue == 0 && Definition(kAiUpdateTickMs).minValue == -1 &&
	      Definition(kAiUpdateTickMs).maxValue == 100);
	CHECK(strcmp(Definition(kAiUpdateTickMs).section, "Performance") == 0);
	CHECK(FindKey("aiupdatetickms", 14) == kAiUpdateTickMs && FindKey("AiUpdateTickM", 13) == kCount);
	const char* good[] = {"-1", "0", "1", "50", "100", " 0 ", "\"0\"", "0 ; on"};
	const int goodValue[] = {-1, 0, 1, 50, 100, 0, 0, 0};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiUpdateTickMs = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.AiUpdateTickMs() == goodValue[i] && o.fromFile[kAiUpdateTickMs] == 1 &&
		                o.WhiteFogMask() == 1 && o.fromFile[kWhiteFogMask] == 0;
		if (!ok) printf("  AiUpdateTickMs good value '%s': %u warnings, value %d: %s", good[i], n, o.AiUpdateTickMs(), sg.text);
		CHECK(ok);
	}
	// beside the other sections: each keeps its own value
	Sink s;
	CHECK(P("[Renderer]\nWhiteFogMask = 0\n[Performance]\nAiUpdateTickMs = 0\n", o, s) == 0 && o.AiUpdateTickMs() == 0 &&
	      o.WhiteFogMask() == 0 && o.fromFile[kWhiteFogMask] == 1);
	// a file without the key takes the default 0 (ticket 0566; was the stock pacing -1)
	Sink s5;
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s5) == 0 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
	Sink s6;
	CHECK(P("[Performance]\n", o, s6) == 0 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
	Sink s6e;
	CHECK(P("", o, s6e) == 0 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
	// a commented line (as the default file of older builds wrote it) is no value: the new default 0
	Sink s6c;
	CHECK(P("[Performance]\n; AiUpdateTickMs = -1\n", o, s6c) == 0 && o.AiUpdateTickMs() == 0 &&
	      o.fromFile[kAiUpdateTickMs] == 0);
	// an explicit -1 still gives the stock pacing, from the file, with no warning (ticket 0566)
	Sink s6m;
	CHECK(P("[Performance]\nAiUpdateTickMs = -1\n", o, s6m) == 0 && o.AiUpdateTickMs() == -1 &&
	      o.fromFile[kAiUpdateTickMs] == 1);
	Sink s6n;
	CHECK(P("[Renderer]\nServerRenderer = 1\n[Performance]\nAiSkipVisualDrain = 2\nAiUpdateTickMs = -1\n", o, s6n) == 0 &&
	      o.AiUpdateTickMs() == -1 && o.fromFile[kAiUpdateTickMs] == 1 && o.AiSkipVisualDrain() == 2);
	// out of range and parse errors: the default 0, one warning each
	const char* bad[] = {"101", "-2", "1000", "2147483648", "on", "off", "1.5", "0x10", "", "-", "5ms"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiUpdateTickMs = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0;
		if (!ok) printf("  AiUpdateTickMs bad value '%s': %u warnings, value %d: %s", bad[i], n, o.AiUpdateTickMs(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Performance]\nAiUpdateTickMs = 101\n", o, s3) == 1 && o.AiUpdateTickMs() == 0);
	CHECK(s3.Has("line 2: AiUpdateTickMs = 101: not a whole number from -1 to 100; the default 0 is used"));
	Sink s3m;
	CHECK(P("[Performance]\nAiUpdateTickMs = -2\n", o, s3m) == 1 && o.AiUpdateTickMs() == 0 &&
	      s3m.Has("line 2: AiUpdateTickMs = -2: not a whole number from -1 to 100; the default 0 is used"));
	// an earlier valid value is not kept when the last line is bad (the default wins)
	Sink s7;
	CHECK(P("[Performance]\nAiUpdateTickMs = -1\nAiUpdateTickMs = 200\n", o, s7) == 2 && o.AiUpdateTickMs() == 0 &&
	      o.fromFile[kAiUpdateTickMs] == 0);
	// under the wrong section: honoured with a warning
	Sink s8;
	CHECK(P("[Renderer]\nAiUpdateTickMs = 10\n", o, s8) == 1 && o.AiUpdateTickMs() == 10);
	CHECK(s8.Has("line 2: AiUpdateTickMs belongs in [Performance], not [Renderer]; it is read anyway"));
	// [Performance] is a known section now; option 2's key (ticket 4665) is its own option and leaves this one alone
	Sink s9;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 1\n", o, s9) == 0 && o.AiUpdateTickMs() == 0 &&
	      o.fromFile[kAiUpdateTickMs] == 0 && o.AiSkipVisualDrain() == 1);
	CHECK(!s9.Has("unknown option") && !s9.Has("no option belongs"));
	// the default file lists it commented out at 0 under [Performance] (ticket 0566; -1 before), with the help text
	// naming 0 as the default and -1 as the game's own pacing, and parses back to the defaults
	static char buf[65536];   // 8192 until ticket 4931
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n[Performance]\r\n") != NULL &&
	      strstr(buf, "\r\n; AiUpdateTickMs = 0\r\n") != NULL && strstr(buf, "AiUpdateTickMs = -1") == NULL);
	CHECK(strstr(buf, "only while the AI players move (default, highest performance)") != NULL &&   // the owner, 2026-11-22
	      strstr(buf, "-1 = as the game does it: every 100 ms at most") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
}

// Ticket 4665 (D165 option 2): [Performance] AiSkipVisualDrain, 0 (default, stock), 1 or (ticket 0571, D191) 2 = value
// 1 with the hold at AI gaps; everything else gives the default with one warning.
void TestAiSkipVisualDrain()
{
	Options o;
	CHECK(o.AiSkipVisualDrain() == 0 && o.fromFile[kAiSkipVisualDrain] == 0);
	CHECK(Definition(kAiSkipVisualDrain).defaultValue == 0 && Definition(kAiSkipVisualDrain).minValue == 0 &&
	      Definition(kAiSkipVisualDrain).maxValue == 2);
	CHECK(strcmp(Definition(kAiSkipVisualDrain).section, "Performance") == 0);
	CHECK(FindKey("aiskipvisualdrain", 17) == kAiSkipVisualDrain && FindKey("AiSkipVisualDrai", 16) == kCount);
	const char* good[] = {"0", "1", " 1 ", "\"1\"", "1 ; on", "1 # on", "2", " 2 ", "\"2\"", "2 ; hold"};
	const int goodValue[] = {0, 1, 1, 1, 1, 1, 2, 2, 2, 2};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiSkipVisualDrain = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.AiSkipVisualDrain() == goodValue[i] && o.fromFile[kAiSkipVisualDrain] == 1 &&
		                o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0;
		if (!ok) printf("  AiSkipVisualDrain good value '%s': %u warnings, value %d: %s", good[i], n, o.AiSkipVisualDrain(), sg.text);
		CHECK(ok);
	}
	// both options of [Performance] together: each keeps its own value
	Sink s;
	CHECK(P("[Performance]\nAiUpdateTickMs = 0\nAiSkipVisualDrain = 1\n", o, s) == 0 && o.AiUpdateTickMs() == 0 &&
	      o.AiSkipVisualDrain() == 1 && o.fromFile[kAiUpdateTickMs] == 1 && o.fromFile[kAiSkipVisualDrain] == 1);
	// a file without the key keeps the stock pacing
	Sink s5;
	CHECK(P("[Performance]\nAiUpdateTickMs = 0\n", o, s5) == 0 && o.AiSkipVisualDrain() == 0 &&
	      o.fromFile[kAiSkipVisualDrain] == 0);
	// out of range and parse errors: the default, one warning each
	const char* bad[] = {"3", "-1", "10", "2147483648", "on", "off", "true", "yes", "1.0", "2.0", "0x2", "", "-", "1x", "2x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiSkipVisualDrain = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.AiSkipVisualDrain() == 0 && o.fromFile[kAiSkipVisualDrain] == 0;
		if (!ok) printf("  AiSkipVisualDrain bad value '%s': %u warnings, value %d: %s", bad[i], n, o.AiSkipVisualDrain(), sb.text);
		CHECK(ok);
	}
	// ticket 0571: 3 is refused with the default and one warning naming the new range
	Sink s3;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 3\n", o, s3) == 1 && o.AiSkipVisualDrain() == 0 &&
	      o.fromFile[kAiSkipVisualDrain] == 0);
	CHECK(s3.Has("line 2: AiSkipVisualDrain = 3: not a whole number from 0 to 2; the default 0 is used"));
	// value 2 with option 4 and option 3 at its default: each keeps its own value (the proxy decides what 2 needs)
	Sink s10;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 2\nAiDrainUnordered = 1\n", o, s10) == 0 && o.AiSkipVisualDrain() == 2 &&
	      o.AiDrainUnordered() == 1 && o.AiUpdateTickMs() == 0 && o.fromFile[kAiUpdateTickMs] == 0);
	// an earlier 2 is not kept when the last line is bad
	Sink s11;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 2\nAiSkipVisualDrain = 3\n", o, s11) == 2 && o.AiSkipVisualDrain() == 0 &&
	      o.fromFile[kAiSkipVisualDrain] == 0);
	// an earlier valid value is not kept when the last line is bad (the default wins)
	Sink s7;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 1\nAiSkipVisualDrain = on\n", o, s7) == 2 && o.AiSkipVisualDrain() == 0 &&
	      o.fromFile[kAiSkipVisualDrain] == 0);
	CHECK(s7.Has("line 3: AiSkipVisualDrain is set again (first on line 2); the last one counts"));
	// under the wrong section: honoured with a warning
	Sink s8;
	CHECK(P("[Renderer]\nAiSkipVisualDrain = 1\n", o, s8) == 1 && o.AiSkipVisualDrain() == 1);
	CHECK(s8.Has("line 2: AiSkipVisualDrain belongs in [Performance], not [Renderer]; it is read anyway"));
	// the default file lists it commented out at 0 under [Performance], after AiUpdateTickMs, and parses back to defaults
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* tick = strstr(buf, "\r\n; AiUpdateTickMs = 0\r\n");
	const char* skip = strstr(buf, "\r\n; AiSkipVisualDrain = 0\r\n");
	CHECK(n < sizeof(buf) && tick != NULL && skip != NULL && tick < skip);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.AiSkipVisualDrain() == 0 && o.fromFile[kAiSkipVisualDrain] == 0);
}

// Ticket 4675 (D165 option 4): [Performance] AiDrainUnordered, 0 (default, stock) or 1; everything else gives the
// default with one warning. It does not change the other [Performance] keys (the proxy ties it to AiSkipVisualDrain).
void TestAiDrainUnordered()
{
	Options o;
	CHECK(o.AiDrainUnordered() == 0 && o.fromFile[kAiDrainUnordered] == 0);
	CHECK(kAiDrainUnordered == 10 && kCount == 76);   // 11 GameEventsOneCrossing (0504), 14 reserved, 12 and 13 the models' (4875),
	                                                  // 15 HiddenEmbarks (0573), 16-27 [Extras] (4931; 16 before it; 22 4938,
	                                                  // 23-27 epic 0455), 28 ServerCombat (4783)
	CHECK(Definition(kAiDrainUnordered).defaultValue == 0 && Definition(kAiDrainUnordered).minValue == 0 &&
	      Definition(kAiDrainUnordered).maxValue == 1);
	CHECK(strcmp(Definition(kAiDrainUnordered).section, "Performance") == 0);
	CHECK(FindKey("aidrainunordered", 16) == kAiDrainUnordered && FindKey("AiDrainUnordere", 15) == kCount);
	const char* good[] = {"0", "1", " 1 ", "\"1\"", "1 ; on", "1 # on"};
	const int goodValue[] = {0, 1, 1, 1, 1, 1};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiDrainUnordered = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.AiDrainUnordered() == goodValue[i] && o.fromFile[kAiDrainUnordered] == 1 &&
		                o.AiSkipVisualDrain() == 0 && o.fromFile[kAiSkipVisualDrain] == 0 && o.AiUpdateTickMs() == 0;
		if (!ok) printf("  AiDrainUnordered good value '%s': %u warnings, value %d: %s", good[i], n, o.AiDrainUnordered(), sg.text);
		CHECK(ok);
	}
	// the three options of [Performance] together: each keeps its own value
	Sink s;
	CHECK(P("[Performance]\nAiUpdateTickMs = 0\nAiSkipVisualDrain = 1\nAiDrainUnordered = 1\n", o, s) == 0 &&
	      o.AiUpdateTickMs() == 0 && o.AiSkipVisualDrain() == 1 && o.AiDrainUnordered() == 1 &&
	      o.fromFile[kAiDrainUnordered] == 1);
	// a file without the key keeps the stock order
	Sink s5;
	CHECK(P("[Performance]\nAiSkipVisualDrain = 1\n", o, s5) == 0 && o.AiDrainUnordered() == 0 &&
	      o.fromFile[kAiDrainUnordered] == 0);
	// out of range and parse errors: the default, one warning each
	const char* bad[] = {"2", "-1", "10", "2147483648", "on", "off", "true", "yes", "1.0", "0x1", "", "-", "1x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nAiDrainUnordered = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.AiDrainUnordered() == 0 && o.fromFile[kAiDrainUnordered] == 0;
		if (!ok) printf("  AiDrainUnordered bad value '%s': %u warnings, value %d: %s", bad[i], n, o.AiDrainUnordered(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Performance]\nAiDrainUnordered = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: AiDrainUnordered = 2: not a whole number from 0 to 1; the default 0 is used"));
	// an earlier valid value is not kept when the last line is bad (the default wins)
	Sink s7;
	CHECK(P("[Performance]\nAiDrainUnordered = 1\nAiDrainUnordered = on\n", o, s7) == 2 && o.AiDrainUnordered() == 0 &&
	      o.fromFile[kAiDrainUnordered] == 0);
	CHECK(s7.Has("line 3: AiDrainUnordered is set again (first on line 2); the last one counts"));
	// under the wrong section: honoured with a warning
	Sink s8;
	CHECK(P("[Renderer]\nAiDrainUnordered = 1\n", o, s8) == 1 && o.AiDrainUnordered() == 1);
	CHECK(s8.Has("line 2: AiDrainUnordered belongs in [Performance], not [Renderer]; it is read anyway"));
	// the default file lists it commented out at 0 under [Performance], after AiSkipVisualDrain, and parses back to defaults
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* skip = strstr(buf, "\r\n; AiSkipVisualDrain = 0\r\n");
	const char* drain = strstr(buf, "\r\n; AiDrainUnordered = 0\r\n");
	CHECK(n < sizeof(buf) && skip != NULL && drain != NULL && skip < drain);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.AiDrainUnordered() == 0 && o.fromFile[kAiDrainUnordered] == 0);
}

// Ticket 4875 (epic 0561): [Renderer] ServerCities (id 12) and ServerLandmarks (id 13), 0 (default) or 1, each on its
// own; everything else gives the default with one warning. Id 14 is reserved (another branch's): its empty key is never
// found, never written into the default file, and a file cannot set it.
void TestModelOption(Id id, const char* key, Id other)
{
	Options o;
	CHECK(o.Get(id) == 0 && o.fromFile[id] == 0);
	CHECK(Definition(id).defaultValue == 0 && Definition(id).minValue == 0 && Definition(id).maxValue == 1);
	CHECK(strcmp(Definition(id).section, "Renderer") == 0 && strcmp(Definition(id).key, key) == 0);
	const size_t kl = strlen(key);
	char lower[64];
	for (size_t i = 0; i <= kl; ++i) lower[i] = (char)((key[i] >= 'A' && key[i] <= 'Z') ? key[i] - 'A' + 'a' : key[i]);
	CHECK(FindKey(lower, kl) == id && FindKey(key, kl - 1) == kCount);
	char text[160];
	_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\n%s = 1\n", key);
	Sink s;
	CHECK(P(text, o, s) == 0 && o.Get(id) == 1 && o.fromFile[id] == 1 && o.Get(other) == 0 && o.fromFile[other] == 0 &&
	      o.ServerRenderer() == 0 && o.ServerUnits() == 1);
	_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerRenderer = 1\n%s = 0\n", key);
	Sink s1;
	CHECK(P(text, o, s1) == 0 && o.Get(id) == 0 && o.fromFile[id] == 1 && o.ServerRenderer() == 1);
	Sink s2;  // a file without the key keeps the default
	CHECK(P("[Renderer]\nServerRenderer = 1\n", o, s2) == 0 && o.Get(id) == 0 && o.fromFile[id] == 0);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\n%s = %s\n", key, bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.Get(id) == 0 && o.fromFile[id] == 0;
		if (!ok) printf("  %s bad value '%s': %u warnings, value %d: %s", key, bad[i], n, o.Get(id), sb.text);
		CHECK(ok);
	}
	_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\n%s = 2\n", key);
	Sink s3;
	CHECK(P(text, o, s3) == 1);
	char want[160];
	_snprintf_s(want, sizeof(want), _TRUNCATE, "line 2: %s = 2: not a whole number from 0 to 1; the default 0 is used", key);
	CHECK(s3.Has(want));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	_snprintf_s(want, sizeof(want), _TRUNCATE, "\r\n; %s = 0\r\n", key);
	CHECK(n < sizeof(buf) && strstr(buf, want) != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.Get(id) == 0 && o.fromFile[id] == 0);
}

void TestModelOptions()
{
	CHECK(kServerCities == 12 && kServerLandmarks == 13 && kGameEventsOneCrossing == 11 && kFixUnknownWonderBase == 14 &&
	      kCount == 76);   // 16 until 4931, 22 until 4938, 23 until 0455, 28 until 4783
	TestModelOption(kServerCities, "ServerCities", kServerLandmarks);
	TestModelOption(kServerLandmarks, "ServerLandmarks", kServerCities);
	Options o;
	CHECK(o.ServerCities() == 0 && o.ServerLandmarks() == 0);
	Sink s;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerCities = 1\nServerLandmarks = 1\n", o, s) == 0 && o.ServerCities() == 1 &&
	      o.ServerLandmarks() == 1 && o.ServerRenderer() == 1);
	// id 14 is no longer reserved (ticket 0613: [Extras] FixUnknownWonderBase); an empty key is still never found
	CHECK(strcmp(Definition(kFixUnknownWonderBase).key, "FixUnknownWonderBase") == 0 && FindKey("", 0) == kCount &&
	      o.fromFile[kFixUnknownWonderBase] == 0);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n;  = ") == NULL && strstr(buf, "\r\n; = ") == NULL);
	// the order of the default file: by id (AiDrainUnordered, then the models' under a [Renderer] header of their own)
	const char* drain = strstr(buf, "\r\n; AiDrainUnordered = 0\r\n");
	const char* cities = strstr(buf, "\r\n; ServerCities = 0\r\n");
	const char* landmarks = strstr(buf, "\r\n; ServerLandmarks = 0\r\n");
	CHECK(drain && cities && landmarks && drain < cities && cities < landmarks);
	Sink s5;
	CHECK(P("[Performance]\n = 1\n", o, s5) == 1);   // a line without a key sets no option
	CHECK(o.fromFile[kFixUnknownWonderBase] == 0);
}


// Ticket 4804: [Performance] GameEventsOneCrossing, 0 (default) or 1; everything else gives the default with one warning.
void TestGameEventsOneCrossing()
{
	Options o;
	CHECK(o.GameEventsOneCrossing() == 0 && o.fromFile[kGameEventsOneCrossing] == 0);
	CHECK(kGameEventsOneCrossing == 11 && kCount == 76);   // 16 when 0504 was cut; 29 with 4783's ServerCombat (28)
	CHECK(Definition(kGameEventsOneCrossing).defaultValue == 0 && Definition(kGameEventsOneCrossing).minValue == 0 &&
	      Definition(kGameEventsOneCrossing).maxValue == 1);
	CHECK(strcmp(Definition(kGameEventsOneCrossing).section, "Performance") == 0);
	CHECK(FindKey("gameeventsonecrossing", 21) == kGameEventsOneCrossing && FindKey("GameEventsOneCrossin", 20) == kCount);
	Sink s;
	CHECK(P("[Performance]\nGameEventsOneCrossing = 1\n", o, s) == 0 && o.GameEventsOneCrossing() == 1 &&
	      o.fromFile[kGameEventsOneCrossing] == 1 && o.ServerUnits() == 1);
	Sink s1;  // a known key outside its home section is honoured with a warning
	CHECK(P("[Renderer]\nGameEventsOneCrossing = 1\n", o, s1) == 1 && o.GameEventsOneCrossing() == 1);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nGameEventsOneCrossing = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.GameEventsOneCrossing() == 0 && o.fromFile[kGameEventsOneCrossing] == 0;
		if (!ok)
			printf("  GameEventsOneCrossing bad value '%s': %u warnings, value %d: %s", bad[i], n, o.GameEventsOneCrossing(),
			       sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Performance]\nGameEventsOneCrossing = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: GameEventsOneCrossing = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf) && strstr(buf, "\r\n[Performance]\r\n") != NULL &&
	      strstr(buf, "\r\n; GameEventsOneCrossing = 0\r\n") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.GameEventsOneCrossing() == 0 && o.fromFile[kGameEventsOneCrossing] == 0);
}

// Ticket 0573 (D193): [Performance] HiddenEmbarks, 0 (default) or 1; everything else gives the default with one warning.
// (Ids 12-14 were reserved for other branches (K4); 14 since ticket 0613 is [Extras] FixUnknownWonderBase.)
void TestHiddenEmbarks()
{
	Options o;
	CHECK(o.HiddenEmbarks() == 0 && o.fromFile[kHiddenEmbarks] == 0);
	CHECK(kHiddenEmbarks == 15 && kGameEventsOneCrossing == 11 && kFixUnknownWonderBase == 14 && kCount == 76);   // 16 until 4931,
	                                                                                                    // 22 until 4938, 23 until 0455, 28 until 4783
	CHECK(Definition(kHiddenEmbarks).defaultValue == 0 && Definition(kHiddenEmbarks).minValue == 0 &&
	      Definition(kHiddenEmbarks).maxValue == 1);
	CHECK(strcmp(Definition(kHiddenEmbarks).section, "Performance") == 0);
	CHECK(FindKey("hiddenembarks", 13) == kHiddenEmbarks && FindKey("HiddenEmbark", 12) == kCount &&
	      FindKey("HiddenEmbarkss", 14) == kCount);
	CHECK(FindKey("", 0) == kCount);   // (id 14 was reserved here until ticket 0613 filled it)
	const char* good[] = {"0", "1", " 1 ", "\"1\"", "1 ; on"};
	const int goodValue[] = {0, 1, 1, 1, 1};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nHiddenEmbarks = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.HiddenEmbarks() == goodValue[i] && o.fromFile[kHiddenEmbarks] == 1 &&
		                o.AiDrainUnordered() == 0 && o.AiSkipVisualDrain() == 0 && o.AiUpdateTickMs() == 0;
		if (!ok) printf("  HiddenEmbarks good value '%s': %u warnings, value %d: %s", good[i], n, o.HiddenEmbarks(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"2", "-1", "on", "off", "true", "1.0", "", "1x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nHiddenEmbarks = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.HiddenEmbarks() == 0 && o.fromFile[kHiddenEmbarks] == 0;
		if (!ok) printf("  HiddenEmbarks bad value '%s': %u warnings, value %d: %s", bad[i], n, o.HiddenEmbarks(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Performance]\nHiddenEmbarks = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: HiddenEmbarks = 2: not a whole number from 0 to 1; the default 0 is used"));
	Sink s5;   // a line without a key is not a reserved option
	CHECK(P("[Performance]\n = 1\n", o, s5) == 1 && o.fromFile[kFixUnknownWonderBase] == 0);
	// the default file lists it commented out at 0, after AiDrainUnordered, with no empty key line, and parses back
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* drain = strstr(buf, "\r\n; AiDrainUnordered = 0\r\n");
	const char* he = strstr(buf, "\r\n; HiddenEmbarks = 0\r\n");
	CHECK(n < sizeof(buf) && drain != NULL && he != NULL && drain < he && strstr(buf, "\r\n;  = 0\r\n") == NULL &&
	      strstr(buf, "\r\n; = 0\r\n") == NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.HiddenEmbarks() == 0 && o.fromFile[kHiddenEmbarks] == 0);
}

// Ticket 4783 (MC #8627): [Renderer] ServerCombat, 1 (default: route S arms as one with ServerUnits = 1) or 0 (the server
// never asks; stock fights); everything else gives the default with one warning.
void TestServerCombat()
{
	Options o;
	CHECK(o.ServerCombat() == 1 && o.fromFile[kServerCombat] == 0);
	CHECK(kServerCombat == 28 && kCount == 76);
	CHECK(Definition(kServerCombat).defaultValue == 1 && Definition(kServerCombat).minValue == 0 &&
	      Definition(kServerCombat).maxValue == 1);
	CHECK(strcmp(Definition(kServerCombat).section, "Renderer") == 0 && Definition(kServerCombat).category == kCatNone &&
	      Definition(kServerCombat).needsKey == NULL);
	CHECK(FindKey("servercombat", 12) == kServerCombat && FindKey("ServerCombat", 12) == kServerCombat &&
	      FindKey("ServerComba", 11) == kCount);
	CHECK(Extra(o, kServerCombat).why == kExtraNotAnExtra);
	const char* good[] = {"0", "1", " 0 ", "\"0\"", "0 ; off"};
	const int goodValue[] = {0, 1, 0, 0, 0};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerUnits = 1\nServerCombat = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.ServerCombat() == goodValue[i] && o.fromFile[kServerCombat] == 1 &&
		                o.ServerUnits() == 1 && o.ServerRenderer() == 0;
		if (!ok) printf("  ServerCombat good value '%s': %u warnings, value %d: %s", good[i], n, o.ServerCombat(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"2", "-1", "on", "off", "true", "0.0", "", "0x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerCombat = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ServerCombat() == 1 && o.fromFile[kServerCombat] == 0;
		if (!ok) printf("  ServerCombat bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ServerCombat(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nServerCombat = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ServerCombat = 2: not a whole number from 0 to 1; the default 1 is used"));
	// ServerUnits alone leaves it at its default (the proxy reads it only with ServerUnits = 1)
	Sink s6;
	CHECK(P("[Renderer]\nServerRenderer = 1\nServerUnits = 1\n", o, s6) == 0 && o.ServerCombat() == 1 &&
	      o.fromFile[kServerCombat] == 0);
	// the default file lists it commented out at 1 with its help, outside [Extras], and parses back
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* sc = strstr(buf, "\r\n; ServerCombat = 1\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && sc != NULL && extras != NULL && sc < extras &&
	      strstr(buf, "Switch this off if fights look or sound wrong") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ServerCombat() == 1 && o.fromFile[kServerCombat] == 0);
}

// Ticket 0789 (D269, D255): [Renderer] ModelStore, id 40 (39 was 0784's HideTreadEffect, reserved since D316), 1 (default: the
// server's model store) or 0 (ticket 0709's keep); everything else gives the default with one warning
void TestModelStore()
{
	Options o;
	CHECK(o.ModelStore() == 1 && o.fromFile[kModelStore] == 0);
	CHECK(kModelStore == 40 && kReserved39 == 39 && kCount == 76);
	CHECK(Definition(kModelStore).defaultValue == 1 && Definition(kModelStore).minValue == 0 &&
	      Definition(kModelStore).maxValue == 1);
	CHECK(strcmp(Definition(kModelStore).section, "Renderer") == 0 && Definition(kModelStore).category == kCatNone &&
	      Definition(kModelStore).needsKey == NULL && Definition(kModelStore).title != NULL);
	CHECK(Definition(kReserved39).key[0] == 0);   // 0784's HideTreadEffect filled 0789's reserved row; reserved again (D316)
	CHECK(FindKey("modelstore", 10) == kModelStore && FindKey("ModelStore", 10) == kModelStore &&
	      FindKey("ModelStor", 9) == kCount && FindKey("", 0) == kCount);
	CHECK(Extra(o, kModelStore).why == kExtraNotAnExtra);
	const char* good[] = {"0", "1", " 0 ", "\"0\"", "0 ; off"};
	const int goodValue[] = {0, 1, 0, 0, 0};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nModelStore = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.ModelStore() == goodValue[i] && o.fromFile[kModelStore] == 1;
		if (!ok) printf("  ModelStore good value '%s': %u warnings, value %d: %s", good[i], n, o.ModelStore(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"2", "-1", "on", "off", "true", "0.0", "", "0x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nModelStore = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ModelStore() == 1 && o.fromFile[kModelStore] == 0;
		if (!ok) printf("  ModelStore bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ModelStore(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Renderer]\nModelStore = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ModelStore = 2: not a whole number from 0 to 1; the default 1 is used"));
	// the default file lists it commented out at 1 with its help, outside [Extras], and parses back
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* ms = strstr(buf, "\r\n; ModelStore = 1\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && ms != NULL && extras != NULL && ms < extras &&
	      strstr(buf, "flashes away for a frame") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ModelStore() == 1 && o.fromFile[kModelStore] == 0);
}

// Ticket 0925 (D255): [Performance] ModelCaptureStaging, id 48 (47 is 4987's AirRebaseFlight), 0 (the capture reads
// driver memory as before) or 1 (no read: stagings forwarded; the default since beta 6, D340, ticket 0980); everything
// else gives the default with one warning
void TestModelCaptureStaging()
{
	Options o;
	CHECK(o.ModelCaptureStaging() == 1 && o.fromFile[kModelCaptureStaging] == 0);
	CHECK(kModelCaptureStaging == 48 && kAirRebaseFlight == 47 && kCount == 76);
	const Def& d = Definition(kModelCaptureStaging);
	CHECK(d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1);
	CHECK(strcmp(d.section, "Performance") == 0 && strcmp(d.key, "ModelCaptureStaging") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.title != NULL && !d.testOnly);
	CHECK(FindKey("modelcapturestaging", 19) == kModelCaptureStaging && FindKey("ModelCaptureStagin", 18) == kCount);
	CHECK(Extra(o, kModelCaptureStaging).why == kExtraNotAnExtra);
	const char* good[] = {"0", "1", " 1 ", "\"1\"", "1 ; on"};
	const int goodValue[] = {0, 1, 1, 1, 1};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nModelCaptureStaging = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.ModelCaptureStaging() == goodValue[i] && o.fromFile[kModelCaptureStaging] == 1;
		if (!ok) printf("  ModelCaptureStaging good value '%s': %u warnings, value %d: %s", good[i], n, o.ModelCaptureStaging(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"2", "-1", "on", "off", "true", "1.0", "", "0x1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nModelCaptureStaging = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.ModelCaptureStaging() == 1 && o.fromFile[kModelCaptureStaging] == 0;
		if (!ok) printf("  ModelCaptureStaging bad value '%s': %u warnings, value %d: %s", bad[i], n, o.ModelCaptureStaging(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Performance]\nModelCaptureStaging = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: ModelCaptureStaging = 2: not a whole number from 0 to 1; the default 1 is used"));
	// ticket 0980 (D340): an update from 0.1b5h3, whose file cannot name the key (it is new in beta 6), takes the default 1;
	// a line the player wrote keeps its value; a commented line (as a default file writes it) counts as no line
	{
		Sink su;
		CHECK(P("[Performance]\r\nAiUpdateTickMs = 0\r\nHiddenEmbarks = 1\r\n", o, su) == 0 && o.ModelCaptureStaging() == 1 &&
		      o.fromFile[kModelCaptureStaging] == 0);
		CHECK(P("[Performance]\r\nModelCaptureStaging = 0\r\n", o, su) == 0 && o.ModelCaptureStaging() == 0 &&
		      o.fromFile[kModelCaptureStaging] == 1);
		CHECK(P("[Performance]\r\n; ModelCaptureStaging = 0\r\n", o, su) == 0 && o.ModelCaptureStaging() == 1 &&
		      o.fromFile[kModelCaptureStaging] == 0);
	}
	// the default file lists it commented out at 1 under [Performance], outside [Extras], and parses back
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* perf = strstr(buf, "\r\n[Performance]\r\n");
	const char* mc = strstr(buf, "\r\n; ModelCaptureStaging = 1\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && perf != NULL && mc != NULL && extras != NULL && perf < mc && mc < extras &&
	      strstr(buf, "avoid reading graphics memory back") != NULL &&
	      strstr(buf, "\r\n;   1 = on (default): the game writes those buffers") != NULL &&
	      strstr(buf, "\r\n;   0 = off: the copy reads that memory as before.\r\n; ModelCaptureStaging = 1\r\n") != NULL);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.ModelCaptureStaging() == 1 && o.fromFile[kModelCaptureStaging] == 0);
}

// Ticket 0959 (fork #21): [Performance] MaxFrameRate, id 49, 0 (default: no cap) to 1000 frames a second; every other
// value gives the default with one warning; in the [Performance] block of the default file after ModelCaptureStaging and
// before [Extras]; its help's value lines cover 0..1000 (the installer page: "0" and "1 to 1000" with a number box).
void TestMaxFrameRate()
{
	Options o;
	CHECK(o.MaxFrameRate() == 0 && o.fromFile[kMaxFrameRate] == 0);
	CHECK(kMaxFrameRate == 49 && kModelCaptureStaging == 48 && kCount == 76);
	const Def& d = Definition(kMaxFrameRate);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1000);
	CHECK(strcmp(d.section, "Performance") == 0 && strcmp(d.key, "MaxFrameRate") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.title != NULL && strlen(d.title) <= 45 && !d.testOnly && d.valueCategory == NULL);
	CHECK(FindKey("maxframerate", 12) == kMaxFrameRate && FindKey("MaxFrameRat", 11) == kCount &&
	      FindKey("MaxFrameRatee", 13) == kCount);
	CHECK(Extra(o, kMaxFrameRate).why == kExtraNotAnExtra);
	int good = 0;
	for (int v = 0; v <= 1000; ++v)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nMaxFrameRate = %d\n", v);
		Options g;
		Sink sg;
		if (P(text, g, sg) == 0 && g.MaxFrameRate() == v && g.fromFile[kMaxFrameRate] == 1) ++good;
		else printf("  MaxFrameRate good value %d: value %d: %s", v, g.MaxFrameRate(), sg.text);
	}
	CHECK(good == 1001);
	const char* spelled[] = {" 60 ", "\"30\"", "60 ; a limit"};
	const int spelledValue[] = {60, 30, 60};
	for (size_t i = 0; i < sizeof(spelled) / sizeof(spelled[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nMaxFrameRate = %s\n", spelled[i]);
		Options g;
		Sink sg;
		const bool ok = P(text, g, sg) == 0 && g.MaxFrameRate() == spelledValue[i] && g.fromFile[kMaxFrameRate] == 1;
		if (!ok) printf("  MaxFrameRate spelled value '%s': value %d: %s", spelled[i], g.MaxFrameRate(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"1001", "-1", "60fps", "sixty", "60.0", "", "0x3C", "on", "99999999999"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nMaxFrameRate = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.MaxFrameRate() == 0 && g.fromFile[kMaxFrameRate] == 0;
		if (!ok) printf("  MaxFrameRate bad value '%s': %u warnings, value %d: %s", bad[i], n, g.MaxFrameRate(), sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Performance]\nMaxFrameRate = 1001\n", g, sb) == 1 &&
		      sb.Has("line 2: MaxFrameRate = 1001: not a whole number from 0 to 1000; the default 0 is used"));
	}
	// the default file lists it commented out at 0 under [Performance], after ModelCaptureStaging, before [Extras], with
	// its two value lines, and parses back to the default
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* perf = strstr(buf, "\r\n[Performance]\r\n");
	const char* mc = strstr(buf, "\r\n; ModelCaptureStaging = 1\r\n");   // 0 until ticket 0980 (D340)
	const char* mf = strstr(buf, "\r\n; MaxFrameRate = 0\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && perf && mc && mf && extras && perf < mc && mc < mf && mf < extras);
	CHECK(strstr(buf, "\r\n;   0 = no limit (default): as the game.\r\n") != NULL &&
	      strstr(buf, "\r\n;   1 to 1000 = at most this many pictures a second, for example 60 or 30.\r\n; MaxFrameRate = 0\r\n") != NULL);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.MaxFrameRate() == 0 && back.fromFile[kMaxFrameRate] == 0);
}

// Ticket 5252 (D255; F1 of 5209, fork #47): [Performance] SaveStreamReadAhead, id 56, 0 or 1, proposed default 1 (the
// owner's call at the merge); no extra. A bad value gives the default with one warning; written under [Performance] after
// MaxFrameRate and before [Extras], commented out at its default.
void TestSaveStreamReadAhead()
{
	Options o;
	CHECK(kSaveStreamReadAhead == 58 && kPlotYieldsOneCrossing == 57 && kCount == 76);
	CHECK(o.SaveStreamReadAhead() == 1 && o.Get(kSaveStreamReadAhead) == 1 && o.fromFile[kSaveStreamReadAhead] == 0);
	const Def& d = Definition(kSaveStreamReadAhead);
	CHECK(d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1 && d.type == kTypeInt);
	CHECK(strcmp(d.section, "Performance") == 0 && strcmp(d.key, "SaveStreamReadAhead") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.title != NULL && d.title[0] && strlen(d.title) <= 45 && !d.testOnly &&
	      d.valueCategory == NULL);
	CHECK(FindKey("savestreamreadahead", 19) == kSaveStreamReadAhead && FindKey("SaveStreamReadAhea", 18) == kCount &&
	      FindKey("SaveStreamReadAheads", 20) == kCount);
	CHECK(Extra(o, kSaveStreamReadAhead).why == kExtraNotAnExtra);
	for (int v = 0; v <= 1; ++v)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nSaveStreamReadAhead = %d\n", v);
		Options g;
		Sink sg;
		CHECK(P(text, g, sg) == 0 && g.SaveStreamReadAhead() == v && g.fromFile[kSaveStreamReadAhead] == 1);
	}
	const char* bad[] = {"2", "-1", "yes", "on", "", "0.5", "1 1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nSaveStreamReadAhead = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.SaveStreamReadAhead() == 1 && g.fromFile[kSaveStreamReadAhead] == 0;
		if (!ok) printf("  SaveStreamReadAhead bad value '%s': %u warnings, value %d: %s", bad[i], n, g.SaveStreamReadAhead(), sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Performance]\nSaveStreamReadAhead = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: SaveStreamReadAhead = 2: not a whole number from 0 to 1; the default 1 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* perf = strstr(buf, "\r\n[Performance]\r\n");
	const char* mf = strstr(buf, "\r\n; MaxFrameRate = 0\r\n");
	const char* own = strstr(buf, "\r\n; SaveStreamReadAhead = 1\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && perf && mf && own && extras && perf < mf && mf < own && own < extras);
	CHECK(strstr(buf, "\r\n;   0 = off: the save is read in small pieces, as before.\r\n; SaveStreamReadAhead = 1\r\n") != NULL);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.SaveStreamReadAhead() == 1 &&
	      back.fromFile[kSaveStreamReadAhead] == 0);
}

// Ticket 5297 (D255; upstream #13810 part one): [Memory] FreeTerrainReserve, id 59, 0 or 1, default 0 until the owner's
// word on the live numbers; no extra. A bad value gives the default with one warning; written in its own [Memory]
// section after [Performance]'s SaveStreamReadAhead and before [Extras], commented out at its default.
void TestFreeTerrainReserve()
{
	Options o;
	CHECK(kFreeTerrainReserve == 59 && kSaveStreamReadAhead == 58 && kCount == 76);
	CHECK(o.FreeTerrainReserve() == 0 && o.Get(kFreeTerrainReserve) == 0 && o.fromFile[kFreeTerrainReserve] == 0);
	const Def& d = Definition(kFreeTerrainReserve);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.type == kTypeInt);
	CHECK(strcmp(d.section, "Memory") == 0 && strcmp(d.key, "FreeTerrainReserve") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.title != NULL && d.title[0] && strlen(d.title) <= 45 && !d.testOnly &&
	      d.valueCategory == NULL);
	CHECK(FindKey("freeterrainreserve", 18) == kFreeTerrainReserve && FindKey("FreeTerrainReserv", 17) == kCount &&
	      FindKey("FreeTerrainReserves", 19) == kCount);
	CHECK(Extra(o, kFreeTerrainReserve).why == kExtraNotAnExtra);
	for (int v = 0; v <= 1; ++v)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Memory]\nFreeTerrainReserve = %d\n", v);
		Options g;
		Sink sg;
		CHECK(P(text, g, sg) == 0 && g.FreeTerrainReserve() == v && g.fromFile[kFreeTerrainReserve] == 1);
	}
	const char* bad[] = {"2", "-1", "yes", "on", "", "0.5", "1 1"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Memory]\nFreeTerrainReserve = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.FreeTerrainReserve() == 0 && g.fromFile[kFreeTerrainReserve] == 0;
		if (!ok) printf("  FreeTerrainReserve bad value '%s': %u warnings, value %d: %s", bad[i], n, g.FreeTerrainReserve(), sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Memory]\nFreeTerrainReserve = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: FreeTerrainReserve = 2: not a whole number from 0 to 1; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* ra = strstr(buf, "\r\n; SaveStreamReadAhead = 1\r\n");
	const char* mem = strstr(buf, "\r\n[Memory]\r\n");
	const char* own = strstr(buf, "\r\n; FreeTerrainReserve = 0\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && ra && mem && own && extras && ra < mem && mem < own && own < extras);
	CHECK(strstr(buf, "\r\n;   0 = off (default): the game keeps the memory it set aside, as before.\r\n; FreeTerrainReserve = 0\r\n") != NULL);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.FreeTerrainReserve() == 0 &&
	      back.fromFile[kFreeTerrainReserve] == 0);
}

// Ticket 5780 (D255; upstream #13810 part two): [Memory] PackTerrain, id 63, 0 or 1, default 0; no extra; counts from the next
// load. Written in [Memory] after FreeTerrainReserve, commented out at its default.
void TestPackTerrain()
{
	Options o;
	CHECK(kPackTerrain == 63 && kWarSongsOnly == 62 && kCount == 76);
	CHECK(o.PackTerrain() == 0 && o.fromFile[kPackTerrain] == 0);
	const Def& d = Definition(kPackTerrain);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.type == kTypeInt && d.live == kLiveNextLoad);
	CHECK(strcmp(d.section, "Memory") == 0 && strcmp(d.key, "PackTerrain") == 0 && d.category == kCatNone && d.needsKey == NULL &&
	      d.title != NULL && d.title[0] && strlen(d.title) <= 45 && !d.testOnly && d.valueCategory == NULL);
	CHECK(FindKey("packterrain", 11) == kPackTerrain && FindKey("PackTerrai", 10) == kCount);
	CHECK(Extra(o, kPackTerrain).why == kExtraNotAnExtra);
	Options g;
	Sink s1;
	CHECK(P("[Memory]\nPackTerrain = 1\n", g, s1) == 0 && g.PackTerrain() == 1 && g.FreeTerrainReserve() == 0);
	const char* bad[] = {"2", "-1", "yes", "", "0.5"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Memory]\nPackTerrain = %s\n", bad[i]);
		Options b;
		Sink sb;
		CHECK(P(text, b, sb) == 1 && b.PackTerrain() == 0 && b.fromFile[kPackTerrain] == 0);
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* first = strstr(buf, "\r\n; FreeTerrainReserve = 0\r\n");
	const char* own = strstr(buf, "\r\n; PackTerrain = 0\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && first && own && extras && first < own && own < extras);
}

// Ticket 5822 (D255; the find of 5807): [Memory] LeaderScenesKept, id 64, -1 to 42, default 0 = automatic; no extra; counts
// from the next load. A bad value gives the default with one warning. Written in [Memory] after FreeTerrainReserve.
void TestLeaderScenesKept()
{
	Options o;
	CHECK(kLeaderScenesKept == 64 && kPackTerrain == 63 && kCount == 76);
	CHECK(o.LeaderScenesKept() == 0 && o.Get(kLeaderScenesKept) == 0 && o.fromFile[kLeaderScenesKept] == 0);   // absent
	const Def& d = Definition(kLeaderScenesKept);
	CHECK(d.defaultValue == 0 && d.minValue == -1 && d.maxValue == 42 && d.type == kTypeInt && d.live == kLiveNextLoad &&
	      d.multiplayer == kMpPictureOnly);
	CHECK(strcmp(d.section, "Memory") == 0 && strcmp(d.key, "LeaderScenesKept") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.title != NULL && d.title[0] && strlen(d.title) <= 45 && !d.testOnly && d.valueCategory == NULL);
	CHECK(FindKey("leadersceneskept", 16) == kLeaderScenesKept && FindKey("LeaderScenesKep", 15) == kCount &&
	      FindKey("LeaderScenes", 12) == kLeaderScenes);
	CHECK(Extra(o, kLeaderScenesKept).why == kExtraNotAnExtra);
	const int good[] = {-1, 0, 1, 4, 42};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Memory]\nLeaderScenesKept = %d\n", good[i]);
		Options g;
		Sink sg;
		CHECK(P(text, g, sg) == 0 && g.LeaderScenesKept() == good[i] && g.fromFile[kLeaderScenesKept] == 1 &&
		      g.FreeTerrainReserve() == 0 && g.LeaderScenes() == 0);
	}
	const char* bad[] = {"-2", "43", "4294967297", "all", "", "1.5", "1 4"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Memory]\nLeaderScenesKept = %s\n", bad[i]);
		Options g;
		Sink sb;
		CHECK(P(text, g, sb) == 1 && g.LeaderScenesKept() == 0 && g.fromFile[kLeaderScenesKept] == 0);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Memory]\nLeaderScenesKept = 43\n", g, sb) == 1 &&
		      sb.Has("line 2: LeaderScenesKept = 43: not a whole number from -1 to 42; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* first = strstr(buf, "\r\n; FreeTerrainReserve = 0\r\n");
	const char* own = strstr(buf, "\r\n; LeaderScenesKept = 0\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && first && own && extras && first < own && own < extras);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.LeaderScenesKept() == 0 && back.fromFile[kLeaderScenesKept] == 0);
}

// Ticket 0635 (MC #9004, #9011; D224, D225): [Proxy] GuardsWhenOff, id 29, default 1 (after 4783's ServerCombat, 28).
void TestGuardsWhenOff()
{
	Options o;
	CHECK(o.GuardsWhenOff() == 1 && o.fromFile[kGuardsWhenOff] == 0);
	CHECK(kServerCombat == 28 && kGuardsWhenOff == 29 && kCount == 76);
	const Def& d = Definition(kGuardsWhenOff);
	CHECK(strcmp(d.key, "GuardsWhenOff") == 0 && strcmp(d.section, "Proxy") == 0 && d.defaultValue == 1 &&
	      d.minValue == 0 && d.maxValue == 1 && d.category == kCatNone && d.needsKey == NULL);
	CHECK(FindKey("guardswhenoff", 13) == kGuardsWhenOff && FindKey("GuardsWhenOf", 12) == kCount &&
	      FindKey("GuardsWhenOfff", 14) == kCount);
	CHECK(Extra(o, kGuardsWhenOff).why == kExtraNotAnExtra);
	const char* good[] = {"0", "1", " 0 ", "\"0\"", "0 ; off"};
	const int goodValue[] = {0, 1, 0, 0, 0};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Proxy]\nGuardsWhenOff = %s\n", good[i]);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && o.GuardsWhenOff() == goodValue[i] && o.fromFile[kGuardsWhenOff] == 1;
		if (!ok) printf("  GuardsWhenOff good value '%s': %u warnings, value %d: %s", good[i], n, o.GuardsWhenOff(), sg.text);
		CHECK(ok);
	}
	const char* bad[] = {"2", "-1", "on", "off", "", "1x"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Proxy]\nGuardsWhenOff = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, o, sb);
		const bool ok = n == 1 && o.GuardsWhenOff() == 1 && o.fromFile[kGuardsWhenOff] == 0;
		if (!ok) printf("  GuardsWhenOff bad value '%s': %u warnings, value %d: %s", bad[i], n, o.GuardsWhenOff(), sb.text);
		CHECK(ok);
	}
	Sink s3;
	CHECK(P("[Proxy]\nGuardsWhenOff = 2\n", o, s3) == 1);
	CHECK(s3.Has("line 2: GuardsWhenOff = 2: not a whole number from 0 to 1; the default 1 is used"));
	Sink s6;   // outside its home section: read, with a warning
	CHECK(P("[Renderer]\nGuardsWhenOff = 0\n", o, s6) == 1 && o.GuardsWhenOff() == 0 &&
	      s6.Has("GuardsWhenOff belongs in [Proxy], not [Renderer]; it is read anyway"));
	// the default file: [Proxy] after ServerCombat's [Renderer] and before [Extras], commented out at 1; parses back
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* sc = strstr(buf, "\r\n; ServerCombat = 1\r\n");
	const char* px = strstr(buf, "\r\n[Proxy]\r\n");
	const char* qg = strstr(buf, "\r\n; GuardsWhenOff = 1\r\n");
	const char* ex = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(n < sizeof(buf) && sc && px && qg && ex && sc < px && px < qg && qg < ex);
	Sink s4;
	CHECK(Parse(buf, n, o, Collect, &s4) == 0 && o.GuardsWhenOff() == 1 && o.fromFile[kGuardsWhenOff] == 0);
}

// Ticket 0745 (D255, 0739's audit gaps G2-G4): [Proxy] KeyboardHookThread (1), [Proxy] LeaderScenes (0) and
// [Performance] RenderFrameJobs (-1), each at the behaviour main had before the key existed.
void TestD255Options()
{
	Options o;
	CHECK(kKeyboardHookThread == 34 && kLeaderScenes == 35 && kRenderFrameJobs == 36 && kCount == 76);
	CHECK(o.KeyboardHookThread() == 1 && o.LeaderScenes() == 0 && o.RenderFrameJobs() == -1);
	CHECK(o.fromFile[kKeyboardHookThread] == 0 && o.fromFile[kLeaderScenes] == 0 && o.fromFile[kRenderFrameJobs] == 0);
	struct Row
	{
		Id id;
		const char* section;
		const char* key;
		int def, lo, hi;
	};
	const Row rows[] = {{kKeyboardHookThread, "Proxy", "KeyboardHookThread", 1, 0, 1},
	                    {kLeaderScenes, "Proxy", "LeaderScenes", 0, 0, 2},
	                    {kRenderFrameJobs, "Performance", "RenderFrameJobs", -1, -1, 8}};
	for (size_t r = 0; r < sizeof(rows) / sizeof(rows[0]); ++r)
	{
		const Row& w = rows[r];
		const Def& d = Definition(w.id);
		CHECK(strcmp(d.key, w.key) == 0 && strcmp(d.section, w.section) == 0 && d.defaultValue == w.def &&
		      d.minValue == w.lo && d.maxValue == w.hi && d.category == kCatNone && d.needsKey == NULL && d.title &&
		      d.testOnly == 0 && d.valueCategory == NULL);
		const size_t kl = strlen(w.key);
		char lower[64];
		for (size_t i = 0; i <= kl; ++i) lower[i] = (char)((w.key[i] >= 'A' && w.key[i] <= 'Z') ? w.key[i] + 32 : w.key[i]);
		CHECK(FindKey(lower, kl) == w.id && FindKey(w.key, kl - 1) == kCount);
		CHECK(Extra(o, w.id).why == kExtraNotAnExtra);
		for (int v = w.lo; v <= w.hi; ++v)   // every value in range is read from the file, without a warning
		{
			char text[128];
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[%s]\n%s = %d\n", w.section, w.key, v);
			Options g;
			Sink sg;
			const unsigned n = P(text, g, sg);
			const bool ok = n == 0 && g.Get(w.id) == v && g.fromFile[w.id] == 1;
			if (!ok) printf("  %s good value %d: %u warnings, value %d: %s", w.key, v, n, g.Get(w.id), sg.text);
			CHECK(ok);
		}
		const int badInt[] = {w.lo - 1, w.hi + 1};
		for (int b = 0; b < 2; ++b)   // out of range: one warning, the default
		{
			char text[128];
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[%s]\n%s = %d\n", w.section, w.key, badInt[b]);
			Options g;
			Sink sb;
			const unsigned n = P(text, g, sb);
			char want[200];
			_snprintf_s(want, sizeof(want), _TRUNCATE,
			            "line 2: %s = %d: not a whole number from %d to %d; the default %d is used", w.key, badInt[b], w.lo,
			            w.hi, w.def);
			const bool ok = n == 1 && g.Get(w.id) == w.def && g.fromFile[w.id] == 0 && sb.Has(want);
			if (!ok) printf("  %s bad value %d: %u warnings, value %d: %s", w.key, badInt[b], n, g.Get(w.id), sb.text);
			CHECK(ok);
		}
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[%s]\n%s = auto\n", w.section, w.key);
		Options g;
		Sink sa;
		CHECK(P(text, g, sa) == 1 && g.Get(w.id) == w.def && g.fromFile[w.id] == 0);
	}
	// the default file: each commented out at its default, in its section, and the file parses back to the defaults
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* gw = strstr(buf, "\r\n; GuardsWhenOff = 1\r\n");
	const char* kh = strstr(buf, "\r\n; KeyboardHookThread = 1\r\n");
	const char* ls = strstr(buf, "\r\n; LeaderScenes = 0\r\n");
	const char* fj = strstr(buf, "\r\n; RenderFrameJobs = -1\r\n");
	const char* perf2 = gw ? strstr(gw, "\r\n[Performance]\r\n") : NULL;   // a second [Performance] block, after [Proxy]
	const char* sh = strstr(buf, "\r\n[Shell]\r\n");
	CHECK(n < sizeof(buf) && gw && kh && ls && fj && perf2 && sh && gw < kh && kh < ls && ls < perf2 && perf2 < fj &&
	      fj < sh);
	CHECK(strstr(buf, "\r\n;   -1 = automatic (default)") && strstr(buf, "\r\n;   1 to 8 = that many helper threads.\r\n") &&
	      strstr(buf, "about 32 MB"));
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.KeyboardHookThread() == 1 && back.LeaderScenes() == 0 &&
	      back.RenderFrameJobs() == -1 && back.fromFile[kRenderFrameJobs] == 0);
	// G1: the text option's title is the installer page's checkbox label
	CHECK(strcmp(TextDefinition(kWindowTitlePrefix).title, "Show [VP64] in the window title") == 0);
}

// Ticket 0747 (D255 G5/G5b): [Logs] KeepRuns, id 38, 1..100, default 10 (the proxy's keep_runs before the key): every value
// in range read without a warning, 0, 101, -1 and text give the default with one warning; its own [Logs] block in the
// default file after [Performance] RenderFrameJobs and before [Shell]; its help's one value line covers 1..100 (the
// installer page's one button with a number box).
void TestKeepRuns()
{
	Options o;
	CHECK(kKeepRuns == 38 && kCount == 76 && o.KeepRuns() == 10 && o.fromFile[kKeepRuns] == 0);
	const Def& d = Definition(kKeepRuns);
	CHECK(strcmp(d.section, "Logs") == 0 && strcmp(d.key, "KeepRuns") == 0 && d.defaultValue == 10 && d.minValue == 1 &&
	      d.maxValue == 100 && d.category == kCatNone && d.needsKey == NULL && d.title && strlen(d.title) <= 45 &&
	      d.testOnly == 0 && d.valueCategory == NULL);
	CHECK(FindKey("keepruns", 8) == kKeepRuns && FindKey("KeepRun", 7) == kCount);
	CHECK(Extra(o, kKeepRuns).why == kExtraNotAnExtra);
	int good = 0;
	for (int v = 1; v <= 100; ++v)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Logs]\nKeepRuns = %d\n", v);
		Options g;
		Sink sg;
		if (P(text, g, sg) == 0 && g.KeepRuns() == v && g.fromFile[kKeepRuns] == 1) ++good;
		else printf("  KeepRuns good value %d: value %d: %s", v, g.KeepRuns(), sg.text);
	}
	CHECK(good == 100);
	const char* bad[] = {"0", "101", "-1", "ten", "5x", ""};
	for (size_t b = 0; b < sizeof(bad) / sizeof(bad[0]); ++b)
	{
		char text[64];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Logs]\nKeepRuns = %s\n", bad[b]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.KeepRuns() == 10 && g.fromFile[kKeepRuns] == 0;
		if (!ok) printf("  KeepRuns bad value '%s': %u warnings, value %d: %s", bad[b], n, g.KeepRuns(), sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Logs]\nKeepRuns = 0\n", g, sb) == 1 &&
		      sb.Has("line 2: KeepRuns = 0: not a whole number from 1 to 100; the default 10 is used"));
	}
	{
		Options g;
		Sink sb;   // outside its home section: honoured with a warning (the file's rule)
		CHECK(P("[Proxy]\nKeepRuns = 3\n", g, sb) == 1 && g.KeepRuns() == 3);
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* fj = strstr(buf, "\r\n; RenderFrameJobs = -1\r\n");
	const char* logs = strstr(buf, "\r\n[Logs]\r\n");
	const char* kr = strstr(buf, "\r\n; KeepRuns = 10\r\n");
	const char* sh = strstr(buf, "\r\n[Shell]\r\n");
	CHECK(n < sizeof(buf) && fj && logs && kr && sh && fj < logs && logs < kr && kr < sh);
	CHECK(logs && strstr(logs + 1, "\r\n[Logs]\r\n") == NULL);   // one [Logs] block
	CHECK(strstr(buf, "\r\n;   1 to 100 = keep that many of each (default 10); the newest is always kept.\r\n; KeepRuns = 10\r\n"));
	CHECK(strstr(buf, "Logs\\VP64\\run") != NULL);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.KeepRuns() == 10 && back.fromFile[kKeepRuns] == 0);
}

// Ticket 0784 (D268, D255) made [Renderer] HideTreadEffect (id 39, 0 to 1, default 1); the owner, D316, 2026-11-28 (ticket
// 0896), removed it as an option (the tread filter is a bug fix, always on while ServerUnits = 1): id 39 is a reserved row,
// and a player's line for the old key, 0 or 1 or anything else, is an unknown option (one warning, ignored, no value moves).
void TestHideTreadEffect()
{
	CHECK(kReserved39 == 39 && kKeepRuns == 38 && kModelStore == 40 && kCount == 76);   // kCount unchanged: ids never renumber
	const Def& d = Definition(kReserved39);
	CHECK(d.key[0] == 0 && d.title == NULL && d.category == kCatNone && d.needsKey == NULL &&
	      strcmp(d.section, "Renderer") == 0 && d.testOnly == 0 && d.valueCategory == NULL);
	CHECK(FindKey("hidetreadeffect", 15) == kCount && FindKey("HideTreadEffect", 15) == kCount);
	Options o;
	CHECK(Extra(o, kReserved39).why == kExtraNotAnExtra && o.fromFile[kReserved39] == 0);
	const char* lines[] = {"0", "1", "2", "yes", ""};
	for (size_t b = 0; b < sizeof(lines) / sizeof(lines[0]); ++b)
	{
		char text[96];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\nServerUnits = 1\nHideTreadEffect = %s\n", lines[b]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		bool ok = n == 1 && sb.Has("line 3: unknown option 'HideTreadEffect' (ignored)") && g.ServerUnits() == 1 &&
		          g.fromFile[kServerUnits] == 1;
		for (int i = 0; i < kCount; ++i)
			if (i != kServerUnits && (g.value[i] != Definition((Id)i).defaultValue || g.fromFile[i] != 0)) ok = false;
		if (!ok) printf("  HideTreadEffect line '%s': %u warnings: %s", lines[b], n, sb.text);
		CHECK(ok);
	}
	{
		// an old file of the patch's own form (the commented line) and the uncommented line beside ModelStore: one
		// warning for the uncommented line only, ModelStore still read
		Options g;
		Sink sb;
		CHECK(P("[Renderer]\n; HideTreadEffect = 1\nHideTreadEffect = 0\nModelStore = 0\n", g, sb) == 1 &&
		      sb.Has("line 3: unknown option 'HideTreadEffect' (ignored)") && g.ModelStore() == 0 && g.fromFile[kModelStore] == 1);
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	// the default file has no line and no help of the old key; ModelStore (40) still sits in a [Renderer] block after
	// [Logs] KeepRuns (38), before the text options' [Shell]
	const char* ms = strstr(buf, "\r\n; ModelStore = 1\r\n");
	const char* kr = strstr(buf, "\r\n; KeepRuns = 10\r\n");
	const char* sh = strstr(buf, "\r\n[Shell]\r\n");
	const char* sec = NULL;
	for (const char* p = strstr(buf, "\r\n["); p && ms && p < ms; p = strstr(p + 1, "\r\n[")) sec = p;
	CHECK(n < sizeof(buf) && strstr(buf, "HideTreadEffect") == NULL && strstr(buf, "tread effect") == NULL);
	CHECK(ms && kr && sh && kr < ms && ms < sh && sec && strncmp(sec, "\r\n[Renderer]\r\n", 14) == 0);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0);
}

// ---------------------------------------------------------------------------------------------------- [Extras] (4931)
// Ticket 4931 (epic 0454, D169/D170; docs/extras/flags-and-messages-design.md section 1).

// E4's review hook (design 1.6): an [Extras] row whose default is not 0 must be named here, in a change that names the maintainer's
// decision in a comment. So a feature's default changes only in a change that also edits this list.
const char* const kApprovedDefaults[] = {
	"EnableBugfixes",   // a category switch: bugfixes on by default (proposal 4.1, approved 2026-11-16)
	"FixAirBases",      // D235 (2) (the owner, 2026-11-22): on by default after its live smoke (ticket 4985, 01:26)
	"FixUnknownWonderBase",   // ticket 0613, MC #13471 (D169: a bugfix is on by default); the owner told at the merge
	"FixMinimapUnexplored",   // ticket 0727 (D169: a bugfix is on by default; the ticket's "default 1", the MC 2026-11-24)
	"FixSmoothWheel",   // ticket 0755 (D255, D169: a bugfix is on by default; proposed 1, the owner confirms at the merge)
	"FixPillageAtOnce",   // ticket 0891: D328 (the owner, 2026-11-29, via the MC #22228): on by default
	"FixHitlessCityStrike",   // ticket 5159 (D255, D169/D170: a bugfix is on by default; the ticket's "default 1", the MC 2026-12-03)
	"FixFieldsOverRoads",   // ticket 5175 (fork #45, D255, D169: a bugfix is on by default; the MC's choice D255 option b, "default 1", 2026-12-03)
	"FixWallBuffers",   // ticket 5899: D432 (the owner, 2026-12-21, "yes, ship FixWallBuffers on by default"; ticket 5872's mend)
	"FixMusicKeptSound",   // ticket 5905: D433 (the owner, 2026-12-21, "yes, ship FixMusicKeptSound on by default"; ticket 5874's mend)
};

bool StartsWith(const char* s, const char* prefix) { return strncmp(s, prefix, strlen(prefix)) == 0; }
bool StartsWithNoCase(const char* s, const char* prefix) { return _strnicmp(s, prefix, strlen(prefix)) == 0; }

// The naming and table rules of design 1.6 over any table of rows (the real one, or a broken one in a negative test).
// Returns the number of violations; each is one line in s.
unsigned ExtrasRuleViolations(const Def* rows, int n, const char* const* approved, size_t nApproved, Sink& s)
{
	unsigned bad = 0;
	char line[300];
#define VIOLATION(...)                                                     \
	do                                                                     \
	{                                                                      \
		_snprintf_s(line, sizeof(line), _TRUNCATE, __VA_ARGS__);          \
		Collect(&s, line);                                                 \
		++bad;                                                             \
	} while (0)
	for (int i = 0; i < n; ++i)
	{
		const Def& d = rows[i];
		const bool keyed = d.key && d.key[0];
		for (int j = 0; keyed && j < i; ++j)
			if (rows[j].key && rows[j].key[0] && _stricmp(rows[j].key, d.key) == 0)
				VIOLATION("row %d: key %s is also row %d's (keys are unique in the whole file)", i, d.key, j);
		const bool extras = strcmp(d.section, "Extras") == 0;
		if (!extras || !keyed)
		{
			if (!extras && d.category != kCatNone) VIOLATION("row %d: %s outside [Extras] has a category", i, d.key);
			if (d.needsKey) VIOLATION("row %d: %s outside [Extras] or without a key needs %s", i, d.key, d.needsKey);
			if (!extras && keyed &&
			    (StartsWithNoCase(d.key, "Enable") || StartsWithNoCase(d.key, "Fix") || StartsWithNoCase(d.key, "Experiment")))
				VIOLATION("row %d: %s outside [Extras] starts with Enable, Fix or Experiment", i, d.key);
			if (extras && !keyed && d.category != kCatNone) VIOLATION("row %d: a reserved [Extras] row has a category", i);
			if (d.valueCategory) VIOLATION("row %d: %s outside [Extras] or without a key has a category per value", i, d.key);
			continue;
		}
		const bool experiment = StartsWith(d.key, "Experiment");
		// ticket 4940 (MC #8261): a row with a category per value (RoadLayout): its key names the thing, not a category;
		// value 0 is stock (kCatNone); every other value a bugfix or a visual addition; the row's category is its first
		// non-zero value's (its place in the default file and on the installer's page)
		if (d.valueCategory)
		{
			if (StartsWithNoCase(d.key, "Fix") || StartsWithNoCase(d.key, "Enable") || StartsWithNoCase(d.key, "Experiment"))
				VIOLATION("row %d: %s has a category per value but starts with Fix, Enable or Experiment", i, d.key);
			if (d.minValue != 0 || d.maxValue < 1)
				VIOLATION("row %d: %s has a category per value but its range %d-%d is not 0 to N", i, d.key, d.minValue, d.maxValue);
			else
			{
				unsigned char first = kCatNone;
				for (int v = d.minValue; v <= d.maxValue; ++v)
				{
					const unsigned char c = d.valueCategory[v - d.minValue];
					if (v == 0 && c != kCatNone) VIOLATION("row %d: %s's value 0 has a category (%d): 0 is stock", i, d.key, (int)c);
					if (v != 0 && c != kCatBugfix && c != kCatVisual)
						VIOLATION("row %d: %s's value %d is neither a bugfix nor a visual addition (%d)", i, d.key, v, (int)c);
					if (v != 0 && first == kCatNone && (c == kCatBugfix || c == kCatVisual)) first = c;
				}
				if (first != kCatNone && d.category != first)
					VIOLATION("row %d: %s's category %d is not its first non-zero value's (%d)", i, d.key, (int)d.category, (int)first);
			}
		}
		switch (d.category)
		{
		case kCatSwitch:
			if (!StartsWith(d.key, "Enable")) VIOLATION("row %d: switch %s does not start with Enable", i, d.key);
			if (d.minValue != 0 || d.maxValue != 1) VIOLATION("row %d: switch %s is not 0-1", i, d.key);
			if (d.needsKey) VIOLATION("row %d: switch %s needs %s", i, d.key, d.needsKey);
			break;
		case kCatBugfix:
			if (!StartsWith(d.key, "Fix") && !experiment && !d.valueCategory)
				VIOLATION("row %d: bugfix %s starts with neither Fix nor Experiment", i, d.key);
			break;
		case kCatVisual:   // (Enable: the rule below, for every non-switch)
			if (StartsWith(d.key, "Fix")) VIOLATION("row %d: visual addition %s starts with Fix", i, d.key);
			break;
		case kCatGameplay:   // ticket 0787: a gameplay change names the change, never a fix or an experiment
			if (StartsWith(d.key, "Fix") || experiment)
				VIOLATION("row %d: gameplay change %s starts with Fix or Experiment", i, d.key);
			break;
		default:
			VIOLATION("row %d: [Extras] row %s has no category (or an unknown one: %d)", i, d.key, (int)d.category);
			continue;
		}
		if (d.category != kCatSwitch && StartsWith(d.key, "Enable"))
			VIOLATION("row %d: %s starts with Enable but is no switch", i, d.key);
		if (d.category != kCatSwitch && (d.minValue > 0 || d.maxValue < 0))
			VIOLATION("row %d: %s's range %d-%d does not hold 0 (0 = stock)", i, d.key, d.minValue, d.maxValue);
		if (experiment && d.defaultValue != 0) VIOLATION("row %d: experiment %s defaults to %d, not 0", i, d.key, d.defaultValue);
		if (d.defaultValue != 0)
		{
			bool ok = false;
			for (size_t k = 0; k < nApproved; ++k) ok = ok || strcmp(approved[k], d.key) == 0;
			if (!ok) VIOLATION("row %d: %s defaults to %d without the maintainer's approval (kApprovedDefaults)", i, d.key, d.defaultValue);
		}
		if (d.needsKey && d.category != kCatSwitch)   // (a switch's need is reported above)
		{
			// the need names an [Extras] bugfix or visual row of this table; following needs never comes back (no cycle)
			int cur = i, steps = 0;
			while (cur >= 0 && rows[cur].needsKey && steps <= n)
			{
				int next = -1;
				for (int j = 0; j < n; ++j)
					if (rows[j].key && rows[j].key[0] && _stricmp(rows[j].key, rows[cur].needsKey) == 0) next = j;
				if (next < 0 || strcmp(rows[next].section, "Extras") != 0 ||
				    (rows[next].category != kCatBugfix && rows[next].category != kCatVisual &&
				     rows[next].category != kCatGameplay))
				{
					if (cur == i) VIOLATION("row %d: %s needs %s, which is no bugfix or visual [Extras] row", i, d.key, d.needsKey);
					break;
				}
				cur = next;
				++steps;
				if (cur == i)
				{
					VIOLATION("row %d: %s needs itself through a cycle", i, d.key);
					break;
				}
			}
		}
	}
#undef VIOLATION
	return bad;
}

void TestExtrasTable()
{
	// ids pinned (MC #7273, K4: never renumbered)
	CHECK(kEnableBugfixes == 16 && kEnableVisualAdditions == 17 && kRoadLayout == 18 && kReserved19 == 19 &&
	      kRoadClearance == 20 && kReserved21 == 21 && kVisibleAreaOutline == 22 && kFixUnitPlacement == 23 &&
	      kGarrisonVisible == 24 && kShipsMoored == 25 && kFixAirBases == 26 && kAirInterceptPatrol == 27 &&
	      kServerCombat == 28 && kGuardsWhenOff == 29 && kRoadJunction == 30 && kRoadJitter == 31 &&
	      kPerimeterGarrisons == 32 && kFixMinimapUnexplored == 33 && kFixSmoothWheel == 37 && kDeferAIDiplomacy == 41 &&
	      kQuickCombatAnimations == 42 && kEnableGameplayChanges == 43 && kFixPillageAtOnce == 46 && kAirRebaseFlight == 47 &&
	      kAirAnimationMaxSeconds == 50 && kCount == 76);   // 23-26: MC #7491, #7901; 27: MC #8114; 28: MC #8627 (4783); 29: MC #9004 (0635);
	                       // 46: ticket 0891 (MC #22209); 47: ticket 4987 (the ticket's next free id);
	                       // 50: ticket 4988 (the ticket's next free id);
	                       // 30-31: MC #10673 (4940); 18 renamed FixRoadLayout -> RoadLayout (4940, MC #8258);
	                       // 32: MC #11877 (4983, D243); 33: ticket 0727; 34-36: ticket 0745 (outside [Extras]);
	                       // 37: ticket 0755; 38: ticket 0747 (outside [Extras]); 41: reserved for 0787 (MC-B #18619);
	                       // 42: ticket 0797 (D270, MC-B #18619); 41 and 43: ticket 0787 (MC #18615, #19072)
	CHECK(strcmp(Definition(kEnableBugfixes).key, "EnableBugfixes") == 0 &&
	      strcmp(Definition(kEnableBugfixes).section, "Extras") == 0 && Definition(kEnableBugfixes).defaultValue == 1 &&
	      Definition(kEnableBugfixes).minValue == 0 && Definition(kEnableBugfixes).maxValue == 1 &&
	      Definition(kEnableBugfixes).category == kCatSwitch && Definition(kEnableBugfixes).needsKey == NULL);
	CHECK(strcmp(Definition(kEnableVisualAdditions).key, "EnableVisualAdditions") == 0 &&
	      strcmp(Definition(kEnableVisualAdditions).section, "Extras") == 0 &&
	      Definition(kEnableVisualAdditions).defaultValue == 0 && Definition(kEnableVisualAdditions).minValue == 0 &&
	      Definition(kEnableVisualAdditions).maxValue == 1 && Definition(kEnableVisualAdditions).category == kCatSwitch);
	for (int id = kReserved19; id <= kReserved21; id += 2)   // 20 is RoadClearance since ticket 4936
		CHECK(Definition((Id)id).key[0] == 0 && strcmp(Definition((Id)id).section, "Extras") == 0 &&
		      Definition((Id)id).category == kCatNone && Definition((Id)id).needsKey == NULL);
	// ticket 0787 (the MC 2026-11-27, #19072): the third category's switch, default 0, and its first member (id 41)
	CHECK(strcmp(Definition(kEnableGameplayChanges).key, "EnableGameplayChanges") == 0 &&
	      strcmp(Definition(kEnableGameplayChanges).section, "Extras") == 0 &&
	      Definition(kEnableGameplayChanges).defaultValue == 0 && Definition(kEnableGameplayChanges).minValue == 0 &&
	      Definition(kEnableGameplayChanges).maxValue == 1 && Definition(kEnableGameplayChanges).category == kCatSwitch &&
	      Definition(kEnableGameplayChanges).needsKey == NULL &&
	      strcmp(Definition(kEnableGameplayChanges).title, "Gameplay changes") == 0);
	CHECK(Definition(kDeferAIDiplomacy).category == kCatGameplay && Extra(Options(), kDeferAIDiplomacy).why == kExtraCategoryOff);
	// every row outside [Extras] keeps kCatNone and no needsKey (the two trailing fields zero)
	for (int i = 0; i < kEnableBugfixes; ++i)
		if (i != kFixUnknownWonderBase)   // ticket 0613: the one [Extras] row below the switches (id reserved under K4)
			CHECK(Definition((Id)i).category == kCatNone && Definition((Id)i).needsKey == NULL);
	CHECK(strcmp(Definition(kFixUnknownWonderBase).section, "Extras") == 0 &&
	      Definition(kFixUnknownWonderBase).category == kCatBugfix && Definition(kFixUnknownWonderBase).needsKey == NULL &&
	      Definition(kFixUnknownWonderBase).defaultValue == 1 && Definition(kFixUnknownWonderBase).minValue == 0 &&
	      Definition(kFixUnknownWonderBase).maxValue == 1);
	// the third category's switch is a row since ticket 0787 (reserved by name until then)
	CHECK(FindKey("EnableGameplayChanges", 21) == kEnableGameplayChanges && FindKey("enablebugfixes", 14) == kEnableBugfixes &&
	      FindKey("ENABLEVISUALADDITIONS", 21) == kEnableVisualAdditions);
	// the rules over the real table: no violation
	static Def rows[kCount];
	for (int i = 0; i < kCount; ++i) rows[i] = Definition((Id)i);
	const size_t nApproved = sizeof(kApprovedDefaults) / sizeof(kApprovedDefaults[0]);
	Sink s;
	const unsigned v = ExtrasRuleViolations(rows, kCount, kApprovedDefaults, nApproved, s);
	if (v) printf("  extras rules: %s", s.text);
	CHECK(v == 0);
	// negative cases: each broken table gives exactly its one violation, named
	static const unsigned char kPvGood[3] = {kCatNone, kCatBugfix, kCatVisual};
	static const unsigned char kPvZero[2] = {kCatBugfix, kCatBugfix};
	static const unsigned char kPvSwitch[2] = {kCatNone, kCatSwitch};
	static const unsigned char kPvOrder[3] = {kCatNone, kCatVisual, kCatBugfix};
	struct Broken
	{
		Def row;
		const char* want;
	};
	const Broken broken[] = {
		{{"Extras", "FixThing", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL}, NULL},   // the control: a good bugfix row
		{{"Extras", "ServerRenderer", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL}, "is also row 1's"},
		{{"Extras", "serverrenderer", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL}, "is also row 1's"},
		// ticket 0787: the third category (reserved by name until then: a row named EnableGameplayChanges was a violation)
		{{"Extras", "EnableGameplayChanges", kTypeInt, 0, 0, 1, "", kCatSwitch, NULL, NULL}, NULL},   // the control
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", kCatGameplay, NULL, NULL}, NULL},                  // the control
		{{"Extras", "FixShiny", kTypeInt, 0, 0, 1, "", kCatGameplay, NULL, NULL}, "gameplay change FixShiny starts with Fix"},
		{{"Extras", "ExperimentShiny", kTypeInt, 0, 0, 1, "", kCatGameplay, NULL, NULL}, "starts with Fix or Experiment"},
		{{"Extras", "EnableShiny", kTypeInt, 0, 0, 1, "", kCatGameplay, NULL, NULL}, "starts with Enable but is no switch"},
		{{"Extras", "Shiny", kTypeInt, 1, 0, 1, "", kCatGameplay, NULL, NULL}, "without the maintainer's approval"},
		{{"Extras", "Shiny", kTypeInt, 0, 1, 2, "", kCatGameplay, NULL, NULL}, "does not hold 0"},
		{{"Renderer", "Shiny", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL}, "outside [Extras] has a category"},
		{{"Renderer", "Shiny", kTypeInt, 0, 0, 1, "", kCatNone, "FixThing", NULL}, "outside [Extras] or without a key needs"},
		{{"Renderer", "FixShiny", kTypeInt, 0, 0, 1, "", kCatNone, NULL, NULL}, "starts with Enable, Fix or Experiment"},
		{{"Performance", "enableShiny", kTypeInt, 0, 0, 1, "", kCatNone, NULL, NULL}, "starts with Enable, Fix or Experiment"},
		{{"Renderer", "ExperimentShiny", kTypeInt, 0, 0, 1, "", kCatNone, NULL, NULL}, "starts with Enable, Fix or Experiment"},
		{{"Extras", "", kTypeInt, 0, 0, 0, "", kCatBugfix, NULL, NULL}, "a reserved [Extras] row has a category"},
		{{"Extras", "ShinySwitch", kTypeInt, 0, 0, 1, "", kCatSwitch, NULL, NULL}, "does not start with Enable"},
		{{"Extras", "EnableShiny", kTypeInt, 0, 0, 2, "", kCatSwitch, NULL, NULL}, "is not 0-1"},
		{{"Extras", "EnableShiny", kTypeInt, 0, 0, 1, "", kCatSwitch, "FixThing", NULL}, "switch EnableShiny needs"},
		{{"Extras", "RoadLayout", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL}, "starts with neither Fix nor Experiment"},
		{{"Extras", "FixShiny", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL}, "visual addition FixShiny starts with Fix"},
		{{"Extras", "EnableShiny", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL}, "starts with Enable but is no switch"},
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", kCatNone, NULL, NULL}, "has no category"},
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", 7, NULL, NULL}, "has no category (or an unknown one: 7)"},
		{{"Extras", "Shiny", kTypeInt, 0, 1, 2, "", kCatVisual, NULL, NULL}, "does not hold 0"},
		{{"Extras", "Shiny", kTypeInt, 0, -2, -1, "", kCatVisual, NULL, NULL}, "does not hold 0"},
		{{"Extras", "Shiny", kTypeInt, 1, 0, 1, "", kCatVisual, NULL, NULL}, "without the maintainer's approval"},
		{{"Extras", "FixShiny", kTypeInt, 1, 0, 1, "", kCatBugfix, NULL, NULL}, "without the maintainer's approval"},
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", kCatVisual, "ServerRenderer", NULL}, "which is no bugfix or visual [Extras] row"},
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", kCatVisual, "NoSuchKey", NULL}, "which is no bugfix or visual [Extras] row"},
		{{"Extras", "Shiny", kTypeInt, 0, 0, 1, "", kCatVisual, "Shiny", NULL}, "through a cycle"},
		// ticket 4940: rows with a category per value (RoadLayout's rule)
		{{"Extras", "RoadShape", kTypeInt, 0, 0, 2, "", kCatBugfix, NULL, NULL, kPvGood}, NULL},   // the control
		{{"Extras", "FixShape", kTypeInt, 0, 0, 2, "", kCatBugfix, NULL, NULL, kPvGood}, "starts with Fix, Enable or Experiment"},
		{{"Extras", "RoadShape", kTypeInt, 0, 0, 0, "", kCatBugfix, NULL, NULL, kPvGood}, "is not 0 to N"},
		{{"Extras", "RoadShape", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL, kPvZero}, "value 0 has a category"},
		{{"Extras", "RoadShape", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL, kPvSwitch}, "neither a bugfix nor a visual"},
		{{"Extras", "RoadShape", kTypeInt, 0, 0, 2, "", kCatBugfix, NULL, NULL, kPvOrder}, "is not its first non-zero value's"},
		{{"Renderer", "Shape", kTypeInt, 0, 0, 2, "", kCatNone, NULL, NULL, kPvGood}, "without a key has a category per value"},
	};
	for (size_t b = 0; b < sizeof(broken) / sizeof(broken[0]); ++b)
	{
		// the real table's first rows plus the broken row (row 1 is ServerRenderer, row 0 BakedTileCameraRadius)
		Def t[3] = {Definition(kBakedTileCameraRadius), Definition(kServerRenderer), broken[b].row};
		Sink sb;
		const unsigned nv = ExtrasRuleViolations(t, 3, kApprovedDefaults, nApproved, sb);
		const bool ok = broken[b].want ? (nv == 1 && sb.Has(broken[b].want)) : nv == 0;
		if (!ok) printf("  extras rules, case %u (%s): %u violations: %s", (unsigned)b, broken[b].row.key, nv, sb.text);
		CHECK(ok);
	}
	// an experiment's default may not be approved away: the experiment rule fires besides the approval rule
	{
		const char* const approvedExp[] = {"ExperimentShiny"};
		Def t[1] = {{"Extras", "ExperimentShiny", kTypeInt, 1, 0, 1, "", kCatVisual, NULL, NULL}};
		Sink sb;
		CHECK(ExtrasRuleViolations(t, 1, approvedExp, 1, sb) == 1 && sb.Has("experiment ExperimentShiny defaults to 1"));
		// an approved feature default passes; the same row without the approval fails
		const char* const approvedFix[] = {"FixShiny"};
		Def u[1] = {{"Extras", "FixShiny", kTypeInt, 1, 0, 1, "", kCatBugfix, NULL, NULL}};
		Sink s1, s2;
		CHECK(ExtrasRuleViolations(u, 1, approvedFix, 1, s1) == 0 && ExtrasRuleViolations(u, 1, NULL, 0, s2) == 1);
		// a two-row cycle; a need chain that ends well; a need on a switch
		Def c[2] = {{"Extras", "FixA", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixB", NULL},
		            {"Extras", "FixB", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixA", NULL}};
		Sink s3;
		CHECK(ExtrasRuleViolations(c, 2, NULL, 0, s3) == 2 && s3.Has("FixA needs itself") && s3.Has("FixB needs itself"));
		Def ch[3] = {{"Extras", "FixA", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixB", NULL},
		             {"Extras", "FixB", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixC", NULL},
		             {"Extras", "FixC", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL}};
		Sink s4;
		CHECK(ExtrasRuleViolations(ch, 3, NULL, 0, s4) == 0);
		Def sw[2] = {{"Extras", "EnableBugfixes", kTypeInt, 1, 0, 1, "", kCatSwitch, NULL, NULL},
		             {"Extras", "FixA", kTypeInt, 0, 0, 1, "", kCatBugfix, "EnableBugfixes", NULL}};
		Sink s5;
		CHECK(ExtrasRuleViolations(sw, 2, kApprovedDefaults, nApproved, s5) == 1 && s5.Has("which is no bugfix"));
	}
}

// The two switches as the parser reads them (design 1.9 TestExtrasSwitches).
void TestExtrasSwitches()
{
	Options o;
	CHECK(o.EnableBugfixes() == 1 && o.EnableVisualAdditions() == 0 && o.fromFile[kEnableBugfixes] == 0 &&
	      o.fromFile[kEnableVisualAdditions] == 0);
	Sink s;
	CHECK(P("[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 1\n", o, s) == 0 && o.EnableBugfixes() == 0 &&
	      o.EnableVisualAdditions() == 1 && o.fromFile[kEnableBugfixes] == 1 && o.fromFile[kEnableVisualAdditions] == 1 &&
	      s.n == 0);
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 0\n", o, s1) == 0 && o.EnableBugfixes() == 1 &&
	      o.EnableVisualAdditions() == 0 && o.fromFile[kEnableBugfixes] == 1 && o.fromFile[kEnableVisualAdditions] == 1);
	const char* keys[] = {"EnableBugfixes", "EnableVisualAdditions"};
	const Id ids[] = {kEnableBugfixes, kEnableVisualAdditions};
	const int defs[] = {1, 0};
	const char* bad[] = {"2", "-1", "on", "yes", "1.0", "", "1x", "off", "true"};
	for (int k = 0; k < 2; ++k)
	{
		for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		{
			char text[128];
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = %s\n", keys[k], bad[i]);
			Sink sb;
			const unsigned n = P(text, o, sb);
			const bool ok = n == 1 && sb.n == 1 && o.Get(ids[k]) == defs[k] && o.fromFile[ids[k]] == 0;
			if (!ok) printf("  %s bad value '%s': %u warnings, value %d: %s", keys[k], bad[i], n, o.Get(ids[k]), sb.text);
			CHECK(ok);
		}
		char text[160], want[200];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = 2\n", keys[k]);
		Sink s2;
		CHECK(P(text, o, s2) == 1);
		_snprintf_s(want, sizeof(want), _TRUNCATE, "line 2: %s = 2: not a whole number from 0 to 1; the default %d is used",
		            keys[k], defs[k]);
		CHECK(s2.Has(want));
		// in another section: honoured, with the "belongs in [Extras]" warning
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Renderer]\n%s = %d\n", keys[k], 1 - defs[k]);
		Sink s3;
		CHECK(P(text, o, s3) == 1 && o.Get(ids[k]) == 1 - defs[k] && o.fromFile[ids[k]] == 1);
		_snprintf_s(want, sizeof(want), _TRUNCATE, "line 2: %s belongs in [Extras], not [Renderer]; it is read anyway", keys[k]);
		CHECK(s3.Has(want));
		// before any section: honoured, with its warning
		_snprintf_s(text, sizeof(text), _TRUNCATE, "%s = %d\n[Extras]\n", keys[k], 1 - defs[k]);
		Sink s4;
		CHECK(P(text, o, s4) == 1 && o.Get(ids[k]) == 1 - defs[k]);
		_snprintf_s(want, sizeof(want), _TRUNCATE, "line 1: %s comes before any section; it belongs in [Extras] and is read anyway",
		            keys[k]);
		CHECK(s4.Has(want));
		// set twice: the last line counts; a bad last line gives the default, not the earlier valid value
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = %d\n%s = %d\n", keys[k], defs[k], keys[k], 1 - defs[k]);
		Sink s5;
		CHECK(P(text, o, s5) == 1 && o.Get(ids[k]) == 1 - defs[k]);
		_snprintf_s(want, sizeof(want), _TRUNCATE, "line 3: %s is set again (first on line 2); the last one counts", keys[k]);
		CHECK(s5.Has(want));
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = %d\n%s = on\n", keys[k], 1 - defs[k], keys[k]);
		Sink s6;
		CHECK(P(text, o, s6) == 2 && o.Get(ids[k]) == defs[k] && o.fromFile[ids[k]] == 0);
	}
	// a switch never touches another option: with both categories off (and with both on), every option outside
	// [Extras] has its default, not from the file, exactly as a file without the lines
	for (int both = 0; both < 2; ++both)
	{
		Sink s7;
		CHECK(P(both ? "[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 1\n"
		             : "[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 0\n",
		        o, s7) == 0);
		bool same = true;
		for (int i = 0; i < kEnableBugfixes; ++i)
			same = same && o.value[i] == Definition((Id)i).defaultValue && o.fromFile[i] == 0;
		CHECK(same && o.EnableBugfixes() == both && o.EnableVisualAdditions() == both);
	}
	// [Extras] is a known section; the reserved rows cannot be set (a line without a key is no option)
	Sink s8;
	CHECK(P("[Extras]\n = 1\n", o, s8) == 1 && !s8.Has("no option belongs to this section"));
	for (int id = kReserved19; id <= kReserved21; ++id) CHECK(o.fromFile[id] == 0 && o.Get((Id)id) == 0);
}

// ExtraOf on synthetic rows: the rules switch -> own flag -> needed extra, by file and by default (design 1.9).
void TestExtraOf()
{
	const Def bug = {"Extras", "FixSynthetic", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL};
	const Def vis = {"Extras", "SyntheticPolish", kTypeInt, 0, 0, 2, "", kCatVisual, NULL, NULL};
	const Def needy = {"Extras", "FixSyntheticB", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixSynthetic", NULL};
	// all four switch x flag combinations, the switch from the file and by default, for a bugfix row and a visual row
	for (int fromFile = 0; fromFile < 2; ++fromFile)
		for (int sw = 0; sw < 2; ++sw)
			for (int flag = 0; flag < 2; ++flag)
				for (int row = 0; row < 2; ++row)
				{
					const Def& d = row ? vis : bug;
					const Id swId = row ? kEnableVisualAdditions : kEnableBugfixes;
					Options o;
					Sink s;
					if (fromFile)
					{
						char text[128];
						_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = %d\n", Definition(swId).key, sw);
						P(text, o, s);
					}
					// by default the bugfix switch is 1 and the visual one 0: those combinations only
					if (!fromFile && sw != Definition(swId).defaultValue) continue;
					const ExtraState e = ExtraOf(d, flag, NULL, o);
					bool ok;
					if (!sw)
						ok = !e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == swId;
					else if (!flag)
						ok = !e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kCount;
					else
						ok = e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kCount;
					if (!ok)
						printf("  ExtraOf %s file=%d switch=%d flag=%d: on %d value %d why %d by %d\n", d.key, fromFile, sw, flag,
						       (int)e.on, e.value, (int)e.why, (int)e.decidedBy);
					CHECK(ok);
				}
	Options on;
	Sink s;
	CHECK(P("[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 1\n", on, s) == 0);
	// a value besides on and off passes through when on, gives 0 when off
	ExtraState e = ExtraOf(vis, 2, NULL, on);
	CHECK(e.on && e.value == 2 && e.why == kExtraOn);
	Options visOff;
	e = ExtraOf(vis, 2, NULL, visOff);
	CHECK(!e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	// the needed extra: off -> kExtraNeedsOff (decidedBy = FindKey of the need: kCount, the row is not in the table)
	const ExtraState needOff = ExtraOf(bug, 0, NULL, on);
	const ExtraState needOn = ExtraOf(bug, 1, NULL, on);
	CHECK(!needOff.on && needOn.on);
	e = ExtraOf(needy, 1, &needOff, on);
	CHECK(!e.on && e.value == 0 && e.why == kExtraNeedsOff && e.decidedBy == kCount);
	e = ExtraOf(needy, 1, &needOn, on);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn);
	// a need named but not given: the safe side, off
	e = ExtraOf(needy, 1, NULL, on);
	CHECK(!e.on && e.why == kExtraNeedsOff);
	// the order of the rules: the switch before the own flag before the need
	Options bugOff;
	Sink s2;
	P("[Extras]\nEnableBugfixes = 0\n", bugOff, s2);
	e = ExtraOf(needy, 0, &needOff, bugOff);
	CHECK(e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	e = ExtraOf(needy, 0, &needOff, on);
	CHECK(e.why == kExtraFlagOff);
	// not an extra: a row of no category, a switch, a row without a key, an unknown category
	const Def none = {"Renderer", "ServerRenderer", kTypeInt, 0, 0, 1, "", kCatNone, NULL, NULL};
	const Def swRow = Definition(kEnableBugfixes);
	const Def empty = {"Extras", "", kTypeInt, 0, 0, 0, "", kCatBugfix, NULL, NULL};
	const Def odd = {"Extras", "Odd", kTypeInt, 0, 0, 1, "", 9, NULL, NULL};
	const Def* nots[] = {&none, &swRow, &empty, &odd};
	for (size_t i = 0; i < sizeof(nots) / sizeof(nots[0]); ++i)
	{
		e = ExtraOf(*nots[i], 1, NULL, on);
		CHECK(!e.on && e.value == 0 && e.why == kExtraNotAnExtra && e.decidedBy == kCount);
	}
}

// Extra() over the table: no extra row exists before the first feature (X3), so every id is no extra (design 1.9).
void TestExtra()
{
	Options o;
	Sink s;
	CHECK(P("[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 1\n", o, s) == 0);
	const int ids[] = {kBakedTileCameraRadius, kServerRenderer, kHiddenEmbarks, kEnableBugfixes, kEnableVisualAdditions,
	                   kGameEventsOneCrossing, kReserved19, kReserved21, kEnableGameplayChanges, kCount, -1, 1000,
	                   -2147483647 - 1};
	for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i)
	{
		const ExtraState e = Extra(o, (Id)ids[i]);
		const bool ok = !e.on && e.value == 0 && e.why == kExtraNotAnExtra && e.decidedBy == kCount;
		if (!ok) printf("  Extra(%d): on %d why %d\n", ids[i], (int)e.on, (int)e.why);
		CHECK(ok);
		if (ids[i] >= 0 && ids[i] < kCount)
		{
			const ExtraState m = o.Extra((Id)ids[i]);
			CHECK(m.on == e.on && m.why == e.why && m.decidedBy == e.decidedBy);
		}
	}
	// the keyed [Extras] rows that are a bugfix or a visual addition: ticket 4938's VisibleAreaOutline (id 22) only (0
	// until 4938); each feature ticket changes this pin
	// and ticket 4934's FixRoadLayout (id 18, RoadLayout since 4940); epic 0455's five unit extras (ids 23-27, 2 rows until
	// them); ticket 4940's RoadJunction and RoadJitter (ids 30-31, 7 rows until them); ticket 4983's PerimeterGarrisons
	// (id 32, D243; 9 rows until it); ticket 0613's FixUnknownWonderBase (id 14, 10 rows until it); ticket 0727's
	// FixMinimapUnexplored (id 33, 11 rows until it); ticket 0755's FixSmoothWheel (id 37, 12 rows until it); ticket
	// 0797's QuickCombatAnimations (id 42, 13 rows until it); ticket 0807's two connection rows (ids 44-45, 14 rows until them);
	// ticket 0891's FixPillageAtOnce (id 46, 16 rows until it); ticket 4987's AirRebaseFlight (id 47, 17 rows until it); ticket
	// 4988's AirAnimationMaxSeconds (id 50, 18 rows until it); ticket 4936's RoadClearance (id 20, 19 rows until it);
	// ticket 5146's RoadConnectionAnyOwner (id 52, 20 rows until it); ticket 5159's FixHitlessCityStrike (id 53, 21 rows
	// until it); ticket 5175's FixFieldsOverRoads (id 54, 22 rows until it); ticket 5213's ExperimentBriefMovement (id 55, 23
	// rows until it); ticket 4989's AircraftDamageSmoke (id 60, 24 rows until it); ticket 5512's WonderPlacement (id 61, 25
	// rows until it); ticket 5548's WarSongsOnly (id 62, 26 rows until it); ticket 5549's LeaderWarThemeAtWar (id 65, 27
	// rows until it); ticket 5872's FixWallBuffers (id 66, 28 rows until it); ticket 5874's FixMusicKeptSound (id 67, 29
	// rows until it)
	int extras = 0, extraIds[30] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	for (int i = 0; i < kCount; ++i)
		if (Definition((Id)i).category == kCatBugfix || Definition((Id)i).category == kCatVisual)
		{
			if (extras < 30) extraIds[extras] = i;
			++extras;
		}
	CHECK(extras == 30 && extraIds[29] == kFixMusicKeptSound && extraIds[28] == kFixWallBuffers && extraIds[27] == kLeaderWarThemeAtWar && extraIds[26] == kWarSongsOnly && extraIds[25] == kWonderPlacement && extraIds[24] == kAircraftDamageSmoke && extraIds[23] == kExperimentBriefMovement && extraIds[22] == kFixFieldsOverRoads &&extraIds[21] == kFixHitlessCityStrike &&extraIds[20] == kRoadConnectionAnyOwner && extraIds[0] == kFixUnknownWonderBase && extraIds[1] == kRoadLayout &&
	      extraIds[2] == kRoadClearance && extraIds[3] == kVisibleAreaOutline && extraIds[4] == kFixUnitPlacement &&
	      extraIds[5] == kGarrisonVisible && extraIds[6] == kShipsMoored && extraIds[7] == kFixAirBases &&
	      extraIds[8] == kAirInterceptPatrol && extraIds[9] == kRoadJunction && extraIds[10] == kRoadJitter &&
	      extraIds[11] == kPerimeterGarrisons && extraIds[12] == kFixMinimapUnexplored && extraIds[13] == kFixSmoothWheel &&
	      extraIds[14] == kQuickCombatAnimations && extraIds[15] == kRoadConnectionLook &&
	      extraIds[16] == kRailConnectionLook && extraIds[17] == kFixPillageAtOnce && extraIds[18] == kAirRebaseFlight &&
	      extraIds[19] == kAirAnimationMaxSeconds);
	// ticket 4936: RoadClearance (id 20, reserved as FixRoadClearance): a visual addition, default 0, range 0-1, no needsKey,
	// off under the defaults, on with EnableVisualAdditions = 1 and its own line, off again with that switch 0
	{
		const Def& d = Definition(kRoadClearance);
		CHECK(strcmp(d.key, "RoadClearance") == 0 && d.category == kCatVisual && d.defaultValue == 0 && d.minValue == 0 &&
		      d.maxValue == 1 && d.needsKey == NULL && d.title != NULL && d.testOnly == 0);
		Options a, b, c;
		Sink s1, s2, s3;
		CHECK(P("", a, s1) == 0 && !Extra(a, kRoadClearance).on);
		CHECK(P("[Extras]\nEnableVisualAdditions = 1\nRoadClearance = 1\n", b, s2) == 0 && Extra(b, kRoadClearance).on &&
		      Extra(b, kRoadClearance).value == 1);
		CHECK(P("[Extras]\nEnableVisualAdditions = 0\nRoadClearance = 1\n", c, s3) == 0 && !Extra(c, kRoadClearance).on &&
		      Extra(c, kRoadClearance).why == kExtraCategoryOff);
	}
	// no row has a category per value since one-off 9081 (RoadLayout, the only one of ticket 4940, is a plain visual
	// addition, the owner 2026-11-23); the rule stays (ExtrasRuleViolations, the RoadShape rows above)
	for (int i = 0; i < kCount; ++i)
		CHECK(Definition((Id)i).valueCategory == NULL);
	// epic 0455's rows (MC #7491, #7901, #8114): key, category, default 0, range 0-1, no needed extra (ServerUnits = 1 is
	// the consumer's check, not a needsKey: needsKey names [Extras] rows only); the two bugfixes under EnableBugfixes, the
	// three visual additions under EnableVisualAdditions, each off under the defaults and on with its switch and its flag
	{
		struct Row
		{
			Id id;
			const char* key;
			unsigned char category;
			int def;   // D235 (2) (the owner, 2026-11-22): FixAirBases defaults to 1 after its live smoke (ticket 4985)
			int max;   // D250 (the owner, 2026-11-24): ShipsMoored 0-2 (1 = look (d), 2 = look (b); ticket 4984)
		};
		const Row rows[] = {{kFixUnitPlacement, "FixUnitPlacement", kCatBugfix, 0, 1},
		                    {kGarrisonVisible, "GarrisonVisible", kCatVisual, 0, 1},
		                    {kShipsMoored, "ShipsMoored", kCatVisual, 0, 2},
		                    {kFixAirBases, "FixAirBases", kCatBugfix, 1, 1},
		                    {kAirInterceptPatrol, "AirInterceptPatrol", kCatVisual, 0, 4},   // ticket 4986: 1-4 = looks (a)-(d)
		                    {kPerimeterGarrisons, "PerimeterGarrisons", kCatVisual, 0, 1},   // ticket 4983 (D243)
		                    {kAirRebaseFlight, "AirRebaseFlight", kCatVisual, 0, 1},         // ticket 4987 (X6c)
		                    {kAircraftDamageSmoke, "AircraftDamageSmoke", kCatVisual, 0, 1}};   // ticket 4989 (X8)
		for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		{
			const Def& d = Definition(rows[i].id);
			const bool rowOk = strcmp(d.section, "Extras") == 0 && strcmp(d.key, rows[i].key) == 0 &&
			                   d.category == rows[i].category && d.needsKey == NULL && d.defaultValue == rows[i].def &&
			                   d.minValue == 0 && d.maxValue == rows[i].max && strstr(d.help, "Needs ServerUnits = 1") != NULL;
			if (!rowOk) printf("  row %d (%s) differs from epic 0455's\n", (int)rows[i].id, rows[i].key);
			CHECK(rowOk);
			CHECK(FindKey(rows[i].key, strlen(rows[i].key)) == rows[i].id);
			const bool bug = rows[i].category == kCatBugfix;
			Options def;
			const ExtraState e0 = Extra(def, rows[i].id);   // defaults: off (own flag 0, or the visual switch 0); a row
			                                                // whose default is 1 (FixAirBases) on under EnableBugfixes' 1
			if (rows[i].def == 1)
				CHECK(e0.on && e0.why == kExtraOn && e0.decidedBy == rows[i].id);
			else
				CHECK(!e0.on && e0.why == (bug ? kExtraFlagOff : kExtraCategoryOff) &&
				      e0.decidedBy == (bug ? rows[i].id : kEnableVisualAdditions));
			char text[200];
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = 1\n%s", rows[i].key,
			            bug ? "" : "EnableVisualAdditions = 1\n");
			Options on;
			Sink so;
			CHECK(P(text, on, so) == 0);
			const ExtraState e1 = Extra(on, rows[i].id);
			CHECK(e1.on && e1.why == kExtraOn && e1.decidedBy == rows[i].id && e1.value == 1);
			// its category switch off: off, whatever its own line says
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = 1\n%s", rows[i].key,
			            bug ? "EnableBugfixes = 0\n" : "EnableVisualAdditions = 0\n");
			Options sw;
			Sink ss;
			P(text, sw, ss);
			const ExtraState e2 = Extra(sw, rows[i].id);
			CHECK(!e2.on && e2.why == kExtraCategoryOff && e2.decidedBy == (bug ? kEnableBugfixes : kEnableVisualAdditions));
			// every value of the range in effect as itself (ShipsMoored's 2: look (b), D250)
			for (int v = 2; v <= rows[i].max; ++v)
			{
				_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\n%s = %d\n%s", rows[i].key, v,
				            bug ? "" : "EnableVisualAdditions = 1\n");
				Options ov;
				Sink sv;
				CHECK(P(text, ov, sv) == 0);
				const ExtraState ev = Extra(ov, rows[i].id);
				CHECK(ev.on && ev.why == kExtraOn && ev.decidedBy == rows[i].id && ev.value == v);
			}
			// out of range: the default (0) with a warning
			_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nEnableVisualAdditions = 1\n%s = %d\n", rows[i].key,
			            rows[i].max + 1);
			Options oor;
			Sink sr;
			CHECK(P(text, oor, sr) == 1 && Extra(oor, rows[i].id).on == (rows[i].def == 1));   // the row's default
		}
		// GarrisonVisible's start-log lines (the unit extras module prints them as "units <line>")
		Options c;
		Sink cs;
		P("[Extras]\nEnableVisualAdditions = 1\nGarrisonVisible = 1\n", c, cs);
		char buf[200];
		DescribeExtra(c, kGarrisonVisible, buf, sizeof(buf));
		CHECK(strcmp(buf, "GarrisonVisible: in effect (GarrisonVisible = 1 from the file; EnableVisualAdditions = 1 from the "
		                  "file)") == 0);
		Options d;
		DescribeExtra(d, kGarrisonVisible, buf, sizeof(buf));
		CHECK(strcmp(buf, "GarrisonVisible: off: EnableVisualAdditions = 0 (default) switches off every visual addition") == 0);
	}
	// RoadLayout (ticket 4934's FixRoadLayout, D212; ticket 4940, D215): default 0 for now, range 0-2, no needed extra; a
	// visual addition with every value since one-off 9081 (the owner, 2026-11-23; was a category per value, 1 a bugfix, MC #8261):
	// EnableVisualAdditions governs 1 and 2 alike, EnableBugfixes neither
	{
		const Def& fr = Definition(kRoadLayout);
		CHECK(strcmp(fr.section, "Extras") == 0 && strcmp(fr.key, "RoadLayout") == 0 && fr.category == kCatVisual &&
		      fr.needsKey == NULL && fr.defaultValue == 0 && fr.minValue == 0 && fr.maxValue == 2 && fr.valueCategory == NULL);
		CHECK(FindKey("roadlayout", 10) == kRoadLayout && FindKey("RoadLayou", 9) == kCount &&
		      FindKey("FixRoadLayout", 13) == kCount);   // the old name is gone (never shipped, MC #8258)
		CHECK(CategoryOf(fr, 0) == kCatVisual && CategoryOf(fr, 1) == kCatVisual && CategoryOf(fr, 2) == kCatVisual &&
		      CategoryOf(fr, 3) == kCatVisual && CategoryOf(fr, -1) == kCatVisual &&
		      CategoryOf(Definition(kGarrisonVisible), 1) == kCatVisual);
		struct RCase
		{
			const char* text;
			bool on;
			ExtraWhy why;
			Id decidedBy;
			int value;
			unsigned warnings;
		};
		const RCase rc[] = {
			// the visual switch defaults to 0: stock under the defaults, whatever RoadLayout says
			{"", false, kExtraCategoryOff, kEnableVisualAdditions, 0, 0},
			{"[Extras]\nRoadLayout = 1\n", false, kExtraCategoryOff, kEnableVisualAdditions, 0, 0},
			{"[Extras]\nRoadLayout = 2\n", false, kExtraCategoryOff, kEnableVisualAdditions, 0, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = 0\n", false, kExtraFlagOff, kRoadLayout, 0, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = 1\n", true, kExtraOn, kRoadLayout, 1, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = 2\n", true, kExtraOn, kRoadLayout, 2, 0},
			// the bugfix switch governs no value, either way
			{"[Extras]\nEnableVisualAdditions = 1\nEnableBugfixes = 0\nRoadLayout = 1\n", true, kExtraOn, kRoadLayout, 1, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nEnableBugfixes = 0\nRoadLayout = 2\n", true, kExtraOn, kRoadLayout, 2, 0},
			{"[Extras]\nEnableVisualAdditions = 0\nEnableBugfixes = 1\nRoadLayout = 1\n", false, kExtraCategoryOff,
			 kEnableVisualAdditions, 0, 0},
			// out of range: the default (0) with a warning
			{"[Extras]\nRoadLayout = 3\n", false, kExtraCategoryOff, kEnableVisualAdditions, 0, 1},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = -1\n", false, kExtraFlagOff, kRoadLayout, 0, 1},
		};
		for (size_t i = 0; i < sizeof(rc) / sizeof(rc[0]); ++i)
		{
			Options c;
			Sink cs;
			const unsigned w = P(rc[i].text, c, cs);
			const ExtraState e = Extra(c, kRoadLayout);
			const bool ok = e.on == rc[i].on && e.why == rc[i].why && e.decidedBy == rc[i].decidedBy &&
			                e.value == rc[i].value && w == rc[i].warnings;
			if (!ok)
				printf("  RoadLayout case %u: on %d why %d decidedBy %d value %d warnings %u\n", (unsigned)i, (int)e.on,
				       (int)e.why, (int)e.decidedBy, e.value, w);
			CHECK(ok);
		}
		struct DCase
		{
			const char* text;
			const char* line;
		};
		const DCase dc[] = {
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = 1\n",
			 "RoadLayout: in effect (RoadLayout = 1 from the file; EnableVisualAdditions = 1 from the file)"},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadLayout = 2\n",
			 "RoadLayout: in effect (RoadLayout = 2 from the file; EnableVisualAdditions = 1 from the file)"},
			{"[Extras]\nRoadLayout = 1\n",
			 "RoadLayout: off: EnableVisualAdditions = 0 (default) switches off every visual addition"},
			{"", "RoadLayout: off: EnableVisualAdditions = 0 (default) switches off every visual addition"},
			{"[Extras]\nEnableVisualAdditions = 1\n", "RoadLayout: off: RoadLayout = 0 (default)"},
		};
		for (size_t i = 0; i < sizeof(dc) / sizeof(dc[0]); ++i)
		{
			Options c;
			Sink cs;
			P(dc[i].text, c, cs);
			char buf[200];
			DescribeExtra(c, kRoadLayout, buf, sizeof(buf));
			const bool ok = strcmp(buf, dc[i].line) == 0;
			if (!ok) printf("  RoadLayout line %u: %s\n", (unsigned)i, buf);
			CHECK(ok);
		}
	}
	// RoadJunction and RoadJitter (ticket 4940, MC #10673): visual additions, default 0 (the owner picks from the sheets),
	// no needed extra (the consumer reads them only while RoadLayout = 2 is in effect)
	{
		const Def& j = Definition(kRoadJunction);
		const Def& t = Definition(kRoadJitter);
		CHECK(strcmp(j.section, "Extras") == 0 && strcmp(j.key, "RoadJunction") == 0 && j.category == kCatVisual &&
		      j.needsKey == NULL && j.defaultValue == 0 && j.minValue == 0 && j.maxValue == 3 && j.valueCategory == NULL);
		CHECK(strcmp(t.section, "Extras") == 0 && strcmp(t.key, "RoadJitter") == 0 && t.category == kCatVisual &&
		      t.needsKey == NULL && t.defaultValue == 0 && t.minValue == 0 && t.maxValue == 7 && t.valueCategory == NULL);
		CHECK(FindKey("roadjunction", 12) == kRoadJunction && FindKey("ROADJITTER", 10) == kRoadJitter);
		struct JCase
		{
			const char* text;
			int junction, jitter;   // Extra().value of each
			unsigned warnings;
		};
		const JCase jc[] = {
			{"", 0, 0, 0},
			{"[Extras]\nRoadJunction = 2\nRoadJitter = 5\n", 0, 0, 0},   // the visual switch off: both 0
			{"[Extras]\nEnableVisualAdditions = 1\nRoadJunction = 3\nRoadJitter = 7\n", 3, 7, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadJunction = 1\nRoadJitter = 1\n", 1, 1, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadJunction = 4\nRoadJitter = 8\n", 0, 0, 2},   // out of range: default
			{"[Extras]\nEnableVisualAdditions = 1\nRoadJunction = -1\nRoadJitter = -1\n", 0, 0, 2},
		};
		for (size_t i = 0; i < sizeof(jc) / sizeof(jc[0]); ++i)
		{
			Options c;
			Sink cs;
			const unsigned w = P(jc[i].text, c, cs);
			const ExtraState ej = Extra(c, kRoadJunction), et = Extra(c, kRoadJitter);
			const bool ok = ej.value == jc[i].junction && et.value == jc[i].jitter && w == jc[i].warnings &&
			                ej.on == (jc[i].junction != 0) && et.on == (jc[i].jitter != 0);
			if (!ok)
				printf("  RoadJunction/RoadJitter case %u: %d %d warnings %u\n", (unsigned)i, ej.value, et.value, w);
			CHECK(ok);
		}
	}
	// ticket 0807 (MC #19459): the city connections' look, one visual addition per kind (0 stock's connection look, the
	// default; 1-3 wider; 4-6 two lanes; ticket 5853: 7 two lanes with 4's gap), no needed extra (the server reads them only while RoadLayout is 1 or 2 in effect)
	{
		const Id ids07[2] = {kRoadConnectionLook, kRailConnectionLook};
		const char* keys[2] = {"RoadConnectionLook", "RailConnectionLook"};
		for (int k = 0; k < 2; ++k)
		{
			const Def& d = Definition(ids07[k]);
			CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, keys[k]) == 0 && d.category == kCatVisual &&
			      d.needsKey == NULL && d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 7 &&
			      d.valueCategory == NULL && d.testOnly == 0 && d.title && d.title[0]);
			CHECK(FindKey(keys[k], strlen(keys[k])) == ids07[k]);
		}
		CHECK(FindKey("roadconnectionlook", 18) == kRoadConnectionLook && FindKey("RAILCONNECTIONLOOK", 18) == kRailConnectionLook &&
		      FindKey("RoadConnectionLoo", 17) == kCount);
		struct CCase
		{
			const char* text;
			int road, rail;   // Extra().value of each
			unsigned warnings;
		};
		const CCase cc[] = {
			{"", 0, 0, 0},
			{"[Extras]\nRoadConnectionLook = 2\nRailConnectionLook = 5\n", 0, 0, 0},   // the visual switch off: both 0
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionLook = 2\nRailConnectionLook = 5\n", 2, 5, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionLook = 6\nRailConnectionLook = 1\n", 6, 1, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionLook = 7\nRailConnectionLook = 7\n", 7, 7, 0},   // ticket 5853
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionLook = 8\nRailConnectionLook = -1\n", 0, 0, 2},   // out of range
		};
		for (size_t i = 0; i < sizeof(cc) / sizeof(cc[0]); ++i)
		{
			Options c;
			Sink cs;
			const unsigned w = P(cc[i].text, c, cs);
			const ExtraState er = Extra(c, kRoadConnectionLook), el = Extra(c, kRailConnectionLook);
			const bool ok = w == cc[i].warnings && er.value == cc[i].road && el.value == cc[i].rail && er.on == (cc[i].road != 0) &&
			                el.on == (cc[i].rail != 0);
			if (!ok) printf("  connection look case %u: %d %d warnings %u\n", (unsigned)i, er.value, el.value, w);
			CHECK(ok);
		}
	}
	// ticket 5146: RoadConnectionAnyOwner (id 52), a visual addition 0-1, default 0, no needed extra (the server's feed
	// reads it; the producer draws its bit only under RoadLayout 1 or 2); off under the defaults and with the visual
	// switch 0, on with the switch and its own line, a value outside 0-1 the default with one warning
	{
		const Def& d = Definition(kRoadConnectionAnyOwner);
		CHECK(kRoadConnectionAnyOwner == 52 && strcmp(d.section, "Extras") == 0 && strcmp(d.key, "RoadConnectionAnyOwner") == 0 &&
		      d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 &&
		      d.valueCategory == NULL && d.testOnly == 0 && d.title && d.title[0]);
		CHECK(FindKey("roadconnectionanyowner", 22) == kRoadConnectionAnyOwner &&
		      FindKey("RoadConnectionAnyOwne", 21) == kCount && FindKey("RoadConnectionAnyOwners", 23) == kCount);
		struct ACase
		{
			const char* text;
			int value;
			bool on;
			unsigned warnings;
		};
		const ACase ac[] = {
			{"", 0, false, 0},
			{"[Extras]\nRoadConnectionAnyOwner = 1\n", 0, false, 0},   // the visual switch off
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionAnyOwner = 1\n", 1, true, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionAnyOwner = 0\n", 0, false, 0},
			{"[Extras]\nEnableVisualAdditions = 1\nRoadConnectionAnyOwner = 2\n", 0, false, 1},   // out of range
		};
		for (size_t i = 0; i < sizeof(ac) / sizeof(ac[0]); ++i)
		{
			Options c;
			Sink cs;
			const unsigned w = P(ac[i].text, c, cs);
			const ExtraState e = Extra(c, kRoadConnectionAnyOwner);
			const bool ok = w == ac[i].warnings && e.value == ac[i].value && e.on == ac[i].on;
			if (!ok) printf("  RoadConnectionAnyOwner case %u: %d %d warnings %u\n", (unsigned)i, e.value, (int)e.on, w);
			CHECK(ok);
		}
	}
	// VisibleAreaOutline (ticket 4938): a visual addition with no needed extra, default 0 (E4), range 0-1
	const Def& vo = Definition(kVisibleAreaOutline);
	CHECK(strcmp(vo.section, "Extras") == 0 && strcmp(vo.key, "VisibleAreaOutline") == 0 && vo.category == kCatVisual &&
	      vo.needsKey == NULL && vo.defaultValue == 0 && vo.minValue == 0 && vo.maxValue == 1);
	CHECK(FindKey("visibleareaoutline", 18) == kVisibleAreaOutline && FindKey("VisibleAreaOutlin", 17) == kCount);
	struct Case
	{
		const char* text;
		bool on;
		ExtraWhy why;
		Id decidedBy;
	};
	const Case cases[] = {
		{"", false, kExtraCategoryOff, kEnableVisualAdditions},                                     // all defaults
		{"[Extras]\nVisibleAreaOutline = 1\n", false, kExtraCategoryOff, kEnableVisualAdditions},   // switch default 0
		{"[Extras]\nEnableVisualAdditions = 1\n", false, kExtraFlagOff, kVisibleAreaOutline},       // own flag default 0
		{"[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 0\n", false, kExtraFlagOff, kVisibleAreaOutline},
		{"[Extras]\nEnableVisualAdditions = 0\nVisibleAreaOutline = 1\n", false, kExtraCategoryOff, kEnableVisualAdditions},
		{"[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", true, kExtraOn, kVisibleAreaOutline},
		// E5: the bugfix switch does not govern a visual addition, either way
		{"[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", true, kExtraOn, kVisibleAreaOutline},
		{"[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 0\nVisibleAreaOutline = 1\n", false, kExtraCategoryOff,
		 kEnableVisualAdditions},
		// a value out of range gives the default (0) with a warning: off
		{"[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 2\n", false, kExtraFlagOff, kVisibleAreaOutline},
		// the key honoured in another section (with its warning)
		{"[Renderer]\nVisibleAreaOutline = 1\n[Extras]\nEnableVisualAdditions = 1\n", true, kExtraOn, kVisibleAreaOutline},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
	{
		Options c;
		Sink cs;
		P(cases[i].text, c, cs);
		const ExtraState e = Extra(c, kVisibleAreaOutline);
		const bool ok = e.on == cases[i].on && e.why == cases[i].why && e.decidedBy == cases[i].decidedBy &&
		                e.value == (cases[i].on ? 1 : 0);
		if (!ok)
			printf("  VisibleAreaOutline case %u: on %d why %d decidedBy %d value %d\n", (unsigned)i, (int)e.on, (int)e.why,
			       (int)e.decidedBy, e.value);
		CHECK(ok);
		const ExtraState m = c.Extra(kVisibleAreaOutline);
		CHECK(m.on == e.on && m.why == e.why && m.decidedBy == e.decidedBy);
	}
	// the warnings of the two cases that must warn, and none for the plain ones (negative: a case that warns wrongly)
	{
		Options c;
		Sink cs;
		CHECK(P("[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 2\n", c, cs) == 1);
		Options c2;
		Sink cs2;
		CHECK(P("[Renderer]\nVisibleAreaOutline = 1\n", c2, cs2) == 1);
		Options c3;
		Sink cs3;
		CHECK(P("[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", c3, cs3) == 0);
	}
	// its start-log line
	{
		Options c;
		Sink cs;
		P("[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", c, cs);
		char buf[200];
		DescribeExtra(c, kVisibleAreaOutline, buf, sizeof(buf));
		CHECK(strcmp(buf, "VisibleAreaOutline: in effect (VisibleAreaOutline = 1 from the file; EnableVisualAdditions = 1 "
		                  "from the file)") == 0);
		Options d;
		DescribeExtra(d, kVisibleAreaOutline, buf, sizeof(buf));
		CHECK(strcmp(buf, "VisibleAreaOutline: off: EnableVisualAdditions = 0 (default) switches off every visual addition") == 0);
	}
}

// The start log's lines (design 1.3, 1.4): exact text, and snprintf semantics.
void TestDescribeExtra()
{
	const Def road = {"Extras", "FixRoadLayout", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, NULL};
	const Def bridges = {"Extras", "FixRoadBridges", kTypeInt, 0, 0, 1, "", kCatBugfix, "FixRoadLayout", NULL};
	const Def sharper = {"Extras", "ExperimentSharperTerrain", kTypeInt, 0, 0, 1, "", kCatVisual, NULL, NULL};
	char buf[400];
	Options def;   // defaults: EnableBugfixes = 1, EnableVisualAdditions = 0
	ExtraState e = ExtraOf(road, 1, NULL, def);
	CHECK(DescribeExtraOf(road, 1, true, e, def, buf, sizeof(buf)) == strlen(buf) &&
	      strcmp(buf, "FixRoadLayout: in effect (FixRoadLayout = 1 from the file; EnableBugfixes = 1 default)") == 0);
	Options off;
	Sink s;
	P("[Extras]\nEnableBugfixes = 0\n", off, s);
	e = ExtraOf(road, 1, NULL, off);
	DescribeExtraOf(road, 1, true, e, off, buf, sizeof(buf));
	CHECK(strcmp(buf, "FixRoadLayout: off: EnableBugfixes = 0 (from the file) switches off every bugfix") == 0);
	const ExtraState roadOff = ExtraOf(road, 0, NULL, def);
	e = ExtraOf(bridges, 1, &roadOff, def);
	DescribeExtraOf(bridges, 1, true, e, def, buf, sizeof(buf));
	CHECK(strcmp(buf, "FixRoadBridges: off: it needs FixRoadLayout, which is off") == 0);
	Options visOn;
	Sink s2;
	P("[Extras]\nEnableVisualAdditions = 1\n", visOn, s2);
	e = ExtraOf(sharper, 0, NULL, visOn);
	DescribeExtraOf(sharper, 0, false, e, visOn, buf, sizeof(buf));
	CHECK(strcmp(buf, "ExperimentSharperTerrain: off: ExperimentSharperTerrain = 0 (default)") == 0);
	e = ExtraOf(sharper, 0, NULL, def);
	DescribeExtraOf(sharper, 0, false, e, def, buf, sizeof(buf));
	CHECK(strcmp(buf, "ExperimentSharperTerrain: off: EnableVisualAdditions = 0 (default) switches off every visual "
	                  "addition") == 0);
	DescribeExtraOf(road, 0, true, ExtraOf(road, 0, NULL, def), def, buf, sizeof(buf));
	CHECK(strcmp(buf, "FixRoadLayout: off: FixRoadLayout = 0 (from the file)") == 0);
	// not an extra, by row and by id
	const Def empty = {"Extras", "", kTypeInt, 0, 0, 0, "", kCatNone, NULL, NULL};
	DescribeExtraOf(empty, 0, false, ExtraOf(empty, 0, NULL, def), def, buf, sizeof(buf));
	CHECK(strcmp(buf, "(no key): not an extra") == 0);
	DescribeExtra(def, kServerRenderer, buf, sizeof(buf));
	CHECK(strcmp(buf, "ServerRenderer: not an extra") == 0);
	DescribeExtra(def, kEnableBugfixes, buf, sizeof(buf));
	CHECK(strcmp(buf, "EnableBugfixes: not an extra") == 0);
	DescribeExtra(def, kReserved19, buf, sizeof(buf));
	CHECK(strcmp(buf, "option 19: not an extra") == 0);
	// the real RoadLayout row (ticket 4934's FixRoadLayout, 4940): a visual addition since one-off 9081, so off by the
	// visual switch (default 0) under the defaults
	DescribeExtra(def, kRoadLayout, buf, sizeof(buf));
	CHECK(strcmp(buf, "RoadLayout: off: EnableVisualAdditions = 0 (default) switches off every visual addition") == 0);
	DescribeExtra(def, kCount, buf, sizeof(buf));
	CHECK(strcmp(buf, "option 76: not an extra") == 0);   // 75 until 6046's SyncCheck   // 70 until 5645's five keys   // 69 until 5605's LeanLuaCrossing   // 68 until 5701's TerrainFactor2Grid   // 67 until 5874's FixMusicKeptSound   // 66 until 5872's FixWallBuffers   // 65 until 5549's LeaderWarThemeAtWar   // 64 until 5822's LeaderScenesKept   // 63 until 5780's PackTerrain   // 62 until 5548's WarSongsOnly   // 61 until 5512's WonderPlacement   // 60 until 4989's AircraftDamageSmoke   // 59 until 5297's FreeTerrainReserve   // 58 until 5252's SaveStreamReadAhead   // 57 until 5242's PlotYieldsOneCrossing   // 56 until 5260's ProtonDescriptorHeapOff   // 55 until 5213's ExperimentBriefMovement   // 54 until 5175's FixFieldsOverRoads   // 53 until 5159's FixHitlessCityStrike   // 52 until 5146's RoadConnectionAnyOwner   // 51 until 5203s ServerMinimap   // 50 until 4988's AirAnimationMaxSeconds   // 49 until 0959's MaxFrameRate   // 48 until 0925's ModelCaptureStaging   // 47 until 4987's AirRebaseFlight   // 46 until 0891's FixPillageAtOnce   // 44 until 0807's two rows   // 23 until epic 0455's rows, 28 until 4783's ServerCombat, 29 until 0635,
	                                                      // 30 until 4940's RoadJunction and RoadJitter, 32 until 4983's
	                                                      // PerimeterGarrisons, 33 until 0727's FixMinimapUnexplored, 34
	                                                      // until 0745's rows, 37 until 0755's FixSmoothWheel, 38 until
	                                                      // 0747's KeepRuns, 39 until 0784's HideTreadEffect,
	                                                      // 40 until 0789's ModelStore, 41 until 0797's, 43 until 0787's
	DescribeExtra(def, kDeferAIDiplomacy, buf, sizeof(buf));   // ticket 0787 (the row reserved for it by 0797)
	CHECK(strcmp(buf, "DeferAIDiplomacy: off: EnableGameplayChanges = 0 (default) switches off every gameplay change") == 0);
	DescribeExtra(def, kEnableGameplayChanges, buf, sizeof(buf));
	CHECK(strcmp(buf, "EnableGameplayChanges: not an extra") == 0);
	DescribeExtra(def, kKeepRuns, buf, sizeof(buf));
	CHECK(strcmp(buf, "KeepRuns: not an extra") == 0);   // ticket 0747: outside [Extras]
	DescribeExtra(def, kGuardsWhenOff, buf, sizeof(buf));
	CHECK(strcmp(buf, "GuardsWhenOff: not an extra") == 0);   // ticket 0635: outside [Extras]
	DescribeExtra(def, (Id)-1, buf, sizeof(buf));
	CHECK(strcmp(buf, "option -1: not an extra") == 0);
	// the switches' line
	const size_t sl = DescribeSwitches(def, buf, sizeof(buf));
	CHECK(sl == strlen(buf) && strcmp(buf, "EnableBugfixes = 1 (default), EnableVisualAdditions = 0 (default), "
	                                       "EnableGameplayChanges = 0 (default)") == 0);   // the third since ticket 0787
	DescribeSwitches(off, buf, sizeof(buf));
	CHECK(strcmp(buf, "EnableBugfixes = 0 (from the file), EnableVisualAdditions = 0 (default), "
	                  "EnableGameplayChanges = 0 (default)") == 0);
	// truncation: snprintf semantics (cap 0, 1, 10); the full length is returned every time
	e = ExtraOf(road, 1, NULL, def);
	const size_t full = DescribeExtraOf(road, 1, true, e, def, NULL, 0);
	CHECK(full == strlen("FixRoadLayout: in effect (FixRoadLayout = 1 from the file; EnableBugfixes = 1 default)"));
	char one[1] = {'x'};
	CHECK(DescribeExtraOf(road, 1, true, e, def, one, 1) == full && one[0] == 0);
	char ten[10];
	memset(ten, 'x', sizeof(ten));
	CHECK(DescribeExtraOf(road, 1, true, e, def, ten, sizeof(ten)) == full && strcmp(ten, "FixRoadLa") == 0);
	CHECK(DescribeExtra(def, kServerRenderer, NULL, 0) == strlen("ServerRenderer: not an extra"));
	CHECK(DescribeExtra(def, kReserved19, ten, sizeof(ten)) == strlen("option 19: not an extra") && strcmp(ten, "option 19") == 0);
	CHECK(DescribeSwitches(def, one, 1) == sl && one[0] == 0);
	CHECK(DescribeSwitches(def, ten, sizeof(ten)) == sl && strcmp(ten, "EnableBug") == 0);
}

// The default file's [Extras] block: once, last, the comment block first, then the switches (design 1.5).
void TestDefaultTextExtras()
{
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf));
	const char* ex = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(ex != NULL && strstr(ex + 3, "[Extras]") == NULL && strstr(buf, "[Extras]") == ex + 2);   // once
	if (!ex) return;
	CHECK(strstr(ex + 2, "\r\n[") == NULL);                    // last: no section header after it
	const char* after = ex + strlen("\r\n[Extras]\r\n");
	const char* comment = "; Extras are optional changes to what the patch draws and, as gameplay changes, to how the game";
	CHECK(strncmp(after, comment, strlen(comment)) == 0);
	const char* bf = strstr(buf, "\r\n; EnableBugfixes = 1\r\n");
	const char* va = strstr(buf, "\r\n; EnableVisualAdditions = 0\r\n");
	const char* he = strstr(buf, "\r\n; HiddenEmbarks = 0\r\n");
	CHECK(bf && va && he && he < ex && ex < bf && bf < va);
	// epic 0455's rows in the block, by category: the bugfixes after the road fix, the visual additions after the outline
	// (one-off 9081, the owner 2026-11-23: RoadLayout a visual addition, and the road options RoadLayout, RoadJunction and
	// RoadJitter last among the visual additions, together)
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	const char* fup = strstr(buf, "\r\n; FixUnitPlacement = 0\r\n");
	const char* fab = strstr(buf, "\r\n; FixAirBases = 1\r\n");   // D235 (2): default 1
	const char* outline = strstr(buf, "\r\n; VisibleAreaOutline = 0\r\n");
	const char* sm = strstr(buf, "\r\n; ShipsMoored = 0\r\n");
	const char* aip = strstr(buf, "\r\n; AirInterceptPatrol = 0\r\n");
	const char* rj = strstr(buf, "\r\n; RoadJunction = 0\r\n");
	const char* rw = strstr(buf, "\r\n; RoadJitter = 0\r\n");
	const char* pg = strstr(buf, "\r\n; PerimeterGarrisons = 0\r\n");   // ticket 4983 (D243): id 32, after the other
	                                                                    // visual additions, before the road options
	CHECK(road && fup && fab && outline && sm && va < fup && fup < fab && fab < outline &&
	      outline < sm && aip && sm < aip && pg && aip < pg && rj && rw && pg < road && road < rj && rj < rw);
	// ticket 4987: AirRebaseFlight (id 47) after the other unit extras, before the road options
	const char* arf = strstr(buf, "\r\n; AirRebaseFlight = 0\r\n");
	CHECK(arf && pg < arf && arf < road);
	// ticket 0807: the two city connection rows close the road options, by id (Rail* keys count as road options)
	const char* rcl = strstr(buf, "\r\n; RoadConnectionLook = 0\r\n");
	const char* lcl = strstr(buf, "\r\n; RailConnectionLook = 0\r\n");
	CHECK(rcl && lcl && rw < rcl && rcl < lcl);
	// ticket 5146: RoadConnectionAnyOwner (id 52, a Road* key) after them, the last road option
	const char* rca = strstr(buf, "\r\n; RoadConnectionAnyOwner = 0\r\n");
	CHECK(rca && lcl < rca);
	// ticket 4983 (D243, MC #11877): GarrisonVisible is a test value (Def::testOnly): not in the default file at all, and
	// the only such row; its key is still read (no warning) and documented (TestDocs)
	CHECK(strstr(buf, "GarrisonVisible") == NULL);
	for (int i = 0; i < kCount; ++i) CHECK((Definition((Id)i).testOnly != 0) == (i == kGarrisonVisible));
	{
		Options t;
		Sink st;
		const char* gt = "[Extras]\nEnableVisualAdditions = 1\nGarrisonVisible = 1\n";
		CHECK(Parse(gt, strlen(gt), t, Collect, &st) == 0 &&
		      t.Get(kGarrisonVisible) == 1 && t.fromFile[kGarrisonVisible] == 1 && Extra(t, kGarrisonVisible).on);
	}
	CHECK(strstr(buf, "FixRoadLayout") == NULL);   // the old name is nowhere in the file
	CHECK(strstr(ex, "\r\n;  = ") == NULL && strstr(ex, "\r\n; = ") == NULL);   // no reserved row written
	// the round trip: 0 warnings, the defaults
	Options o;
	Sink s;
	CHECK(Parse(buf, n, o, Collect, &s) == 0 && o.EnableBugfixes() == 1 && o.EnableVisualAdditions() == 0 &&
	      o.fromFile[kEnableBugfixes] == 0 && o.fromFile[kEnableVisualAdditions] == 0);
	// uncommenting both switch lines and setting them gives a file that sets them, with no warning
	static char edited[65536];
	strcpy_s(edited, buf);
	char* p = strstr(edited, "; EnableBugfixes = 1");
	char* q = strstr(edited, "; EnableVisualAdditions = 0");
	CHECK(p && q);
	if (p && q)
	{
		p[0] = ' ';
		p[strlen("; EnableBugfixes = ")] = '0';
		q[0] = ' ';
		q[strlen("; EnableVisualAdditions = ")] = '1';
		Sink s2;
		CHECK(Parse(edited, strlen(edited), o, Collect, &s2) == 0 && o.EnableBugfixes() == 0 &&
		      o.EnableVisualAdditions() == 1 && o.fromFile[kEnableBugfixes] == 1);
	}
	// the help lines of the switches as the design wrote them (1.2)
	CHECK(strstr(ex, "\r\n; Fixes for things the game draws wrongly (roads, bridges, buildings on roads, ...).\r\n") != NULL);
	CHECK(strstr(ex, "\r\n;   1 = on: every addition below that is switched on is used. The installer asks you about this.\r\n") !=
	      NULL);
}

// The player documentation names every key, its section and its default.
// Ticket 0680: the text options ([Shell] WindowTitlePrefix): defaults, the quoted and unquoted forms, every refusal with
// its warning, and that the whole-number table is untouched by them.
void TestTextOptions()
{
	Options o;
	CHECK(kWindowTitlePrefix == 0 && kTextCount == 1 && kMaxTextBytes == 64);
	CHECK(strcmp(o.WindowTitlePrefix(), "[VP64] ") == 0 && o.textFromFile[kWindowTitlePrefix] == 0);
	CHECK(o.Text(kWindowTitlePrefix) == o.WindowTitlePrefix());
	const TextDef& d = TextDefinition(kWindowTitlePrefix);
	CHECK(strcmp(d.section, "Shell") == 0 && strcmp(d.key, "WindowTitlePrefix") == 0 &&
	      strcmp(d.defaultValue, "[VP64] ") == 0 && d.help && d.help[0] && d.title && d.title[0]);
	CHECK(FindTextKey("windowtitleprefix", 17) == kWindowTitlePrefix && FindTextKey("WindowTitlePrefi", 16) == kTextCount &&
	      FindTextKey("WindowTitlePrefixx", 18) == kTextCount);
	CHECK(FindKey("WindowTitlePrefix", 17) == kCount);   // not in the whole-number table (installer schema, kCount loops)
	struct Good
	{
		const char* line;
		const char* value;
	};
	const Good good[] = {
		{"WindowTitlePrefix = \"[VP64] \"", "[VP64] "},     // the default file's form: the space kept
		{"WindowTitlePrefix = \"\"", ""},                   // empty: the EXE's title unchanged
		{"WindowTitlePrefix =", ""},                        // empty without quotes too
		{"WindowTitlePrefix = [VP64]", "[VP64]"},           // unquoted: trimmed
		{"WindowTitlePrefix = [VP64]   ; a comment", "[VP64]"},
		{"WindowTitlePrefix = \"a ; b # c \"  ; after", "a ; b # c "},  // quoted: ';' and '#' are part of it
		{"WindowTitlePrefix = \"  two  \"# c", "  two  "},
		{"windowtitleprefix = \"x\"", "x"},                 // the key without regard to case
		{"WindowTitlePrefix = \"\xC3\x89t\xC3\xA9 \"", "\xC3\x89t\xC3\xA9 "},  // UTF-8
		{"WindowTitlePrefix = \"1234567890123456789012345678901234567890123456789012345678901234\"",
		 "1234567890123456789012345678901234567890123456789012345678901234"},  // 64 bytes: the most
	};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
	{
		char text[256];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Shell]\n%s\n", good[i].line);
		Sink sg;
		const unsigned n = P(text, o, sg);
		const bool ok = n == 0 && strcmp(o.WindowTitlePrefix(), good[i].value) == 0 && o.textFromFile[kWindowTitlePrefix] == 1;
		if (!ok) printf("  text good '%s': %u warnings, value '%s': %s", good[i].line, n, o.WindowTitlePrefix(), sg.text);
		CHECK(ok);
	}
	struct Bad
	{
		const char* line;
		const char* warning;
	};
	const Bad bad[] = {
		{"WindowTitlePrefix = \"[VP64] ", "has no closing double quote"},
		{"WindowTitlePrefix = \"a\" b", "has text after its closing double quote"},
		{"WindowTitlePrefix = \"12345678901234567890123456789012345678901234567890123456789012345\"", "longer than 64 bytes"},
		{"WindowTitlePrefix = \"a\tb\"", "a control character"},
		{"WindowTitlePrefix = \"\x7F\"", "a control character"},
		{"WindowTitlePrefix = \"\xC2\x85\"", "a control character"},   // U+0085, a C1 control
		{"WindowTitlePrefix = \"\xC3(\"", "not valid UTF-8"},
		{"WindowTitlePrefix = \"\xC0\xAF\"", "not valid UTF-8"},       // overlong
		{"WindowTitlePrefix = \"\xED\xA0\x80\"", "not valid UTF-8"},   // a surrogate
		{"WindowTitlePrefix = \"\xF4\x90\x80\x80\"", "not valid UTF-8"},  // above U+10FFFF
		{"WindowTitlePrefix = \"\xE2\x82\"", "not valid UTF-8"},       // cut short
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[256];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Shell]\nWindowTitlePrefix = \"x\"\n%s\n", bad[i].line);
		Sink sb;
		const unsigned n = P(text, o, sb);
		// the earlier valid line is not kept: the line written last decides (as for the whole numbers)
		const bool ok = n == 2 && sb.Has("is set again") && sb.Has(bad[i].warning) &&
		                strcmp(o.WindowTitlePrefix(), "[VP64] ") == 0 && o.textFromFile[kWindowTitlePrefix] == 0;
		if (!ok) printf("  text bad #%u: %u warnings, value '%s': %s", (unsigned)i, n, o.WindowTitlePrefix(), sb.text);
		CHECK(ok);
	}
	Sink s1;  // the first bad case's exact warning names the line
	CHECK(P("[Shell]\nWindowTitlePrefix = \"[VP64] \n", o, s1) == 1 &&
	      s1.Has("line 2: WindowTitlePrefix = \"[VP64]: has no closing double quote; the default \"[VP64] \" is used"));
	Sink s2;  // another section: read with a warning; before any section too
	CHECK(P("[Renderer]\nWindowTitlePrefix = \"r\"\n", o, s2) == 1 && strcmp(o.WindowTitlePrefix(), "r") == 0 &&
	      s2.Has("line 2: WindowTitlePrefix belongs in [Shell], not [Renderer]; it is read anyway"));
	Sink s3;
	CHECK(P("WindowTitlePrefix = \"q\"\n", o, s3) == 1 && strcmp(o.WindowTitlePrefix(), "q") == 0 &&
	      s3.Has("line 1: WindowTitlePrefix comes before any section; it belongs in [Shell] and is read anyway"));
	Sink s4;  // [Shell] is a known section; a repeated key: the last counts
	CHECK(P("[Shell]\nWindowTitlePrefix = \"a\"\nWindowTitlePrefix = \"b\"\n", o, s4) == 1 &&
	      strcmp(o.WindowTitlePrefix(), "b") == 0 && !s4.Has("no option belongs") &&
	      s4.Has("line 3: WindowTitlePrefix is set again (first on line 2); the last one counts"));
	Sink s5;  // a text option beside whole numbers: each read by its own rule
	CHECK(P("[Renderer]\nServerRenderer = 1\n[Shell]\nWindowTitlePrefix = \"[A] \"\n", o, s5) == 0 &&
	      o.ServerRenderer() == 1 && strcmp(o.WindowTitlePrefix(), "[A] ") == 0);
	o.SetDefaults();
	CHECK(strcmp(o.WindowTitlePrefix(), "[VP64] ") == 0 && o.textFromFile[kWindowTitlePrefix] == 0);
	// the default file: [Shell] with the commented default in quotes, before [Extras]; uncommented it sets the default
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf));
	const char* shell = strstr(buf, "\r\n[Shell]\r\n");
	const char* line = strstr(buf, "\r\n; WindowTitlePrefix = \"[VP64] \"\r\n");
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	CHECK(shell && line && extras && shell < line && line < extras);
	static char edited[65536];
	strcpy_s(edited, buf);
	char* p = strstr(edited, "; WindowTitlePrefix = ");
	CHECK(p != NULL);
	if (p)
	{
		memmove(p, p + 2, strlen(p + 2) + 1);
		Sink se;
		CHECK(Parse(edited, strlen(edited), o, Collect, &se) == 0 && strcmp(o.WindowTitlePrefix(), "[VP64] ") == 0 &&
		      o.textFromFile[kWindowTitlePrefix] == 1);
	}
	// TextValueValid directly: NULL why is allowed
	CHECK(TextValueValid("abc", 3, NULL) && !TextValueValid("a\nb", 3, NULL) && TextValueValid("", 0, NULL));
	const char* why = NULL;
	CHECK(!TextValueValid("\xFF", 1, &why) && why && strcmp(why, "not valid UTF-8") == 0);
}

// Ticket 0613 (MC #13471): [Extras] FixUnknownWonderBase, id 14, a bugfix, 1 by default (D169): in effect by default, off
// with its own 0 or with EnableBugfixes = 0; a bad value gives the default with one warning; written in the [Extras] block.
void TestFixUnknownWonderBase()
{
	Options o;
	CHECK(o.Get(kFixUnknownWonderBase) == 1 && o.fromFile[kFixUnknownWonderBase] == 0);
	CHECK(FindKey("fixunknownwonderbase", 20) == kFixUnknownWonderBase && FindKey("FixUnknownWonderBas", 19) == kCount);
	ExtraState e = Extra(o, kFixUnknownWonderBase);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn);
	Sink s;
	CHECK(P("[Extras]\nFixUnknownWonderBase = 0\n", o, s) == 0 && o.Get(kFixUnknownWonderBase) == 0 &&
	      o.fromFile[kFixUnknownWonderBase] == 1);
	e = Extra(o, kFixUnknownWonderBase);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixUnknownWonderBase);
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o, s1) == 0 && o.Get(kFixUnknownWonderBase) == 1);
	e = Extra(o, kFixUnknownWonderBase);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Sink s2;
	CHECK(P("[Extras]\nFixUnknownWonderBase = 2\n", o, s2) == 1 && o.Get(kFixUnknownWonderBase) == 1 &&
	      o.fromFile[kFixUnknownWonderBase] == 0);
	CHECK(s2.Has("line 2: FixUnknownWonderBase = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* line = strstr(buf, "\r\n; FixUnknownWonderBase = 1\r\n");
	CHECK(n < sizeof(buf) && extras && line && extras < line);
	char d[300];
	DescribeExtra(Options(), kFixUnknownWonderBase, d, sizeof(d));
	CHECK(strstr(d, "FixUnknownWonderBase: in effect") == d);
}

// Ticket 0727: [Extras] FixMinimapUnexplored, id 33, a bugfix, 1 by default (D169): in effect by default, off with its own
// 0 or with EnableBugfixes = 0; a bad value gives the default with one warning; written in the [Extras] block after the
// other bugfixes and before the visual additions.
void TestFixMinimapUnexplored()
{
	Options o;
	CHECK(o.Get(kFixMinimapUnexplored) == 1 && o.fromFile[kFixMinimapUnexplored] == 0);
	CHECK(FindKey("fixminimapunexplored", 20) == kFixMinimapUnexplored && FindKey("FixMinimapUnexplore", 19) == kCount);
	const Def& d = Definition(kFixMinimapUnexplored);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatBugfix && d.needsKey == NULL && d.defaultValue == 1 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0);
	ExtraState e = Extra(o, kFixMinimapUnexplored);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixMinimapUnexplored);
	Sink s;
	CHECK(P("[Extras]\nFixMinimapUnexplored = 0\n", o, s) == 0 && o.Get(kFixMinimapUnexplored) == 0 &&
	      o.fromFile[kFixMinimapUnexplored] == 1);
	e = Extra(o, kFixMinimapUnexplored);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixMinimapUnexplored);
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o, s1) == 0 && o.Get(kFixMinimapUnexplored) == 1);
	e = Extra(o, kFixMinimapUnexplored);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Sink s2;
	CHECK(P("[Extras]\nFixMinimapUnexplored = 2\n", o, s2) == 1 && o.Get(kFixMinimapUnexplored) == 1 &&
	      o.fromFile[kFixMinimapUnexplored] == 0);
	CHECK(s2.Has("line 2: FixMinimapUnexplored = 2: not a whole number from 0 to 1; the default 1 is used"));
	Sink s3;   // outside its home section: honoured with a warning
	CHECK(P("[Renderer]\nFixMinimapUnexplored = 0\n", o, s3) == 1 && o.Get(kFixMinimapUnexplored) == 0);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* fab = strstr(buf, "\r\n; FixAirBases = 1\r\n");
	const char* line = strstr(buf, "\r\n; FixMinimapUnexplored = 1\r\n");
	const char* outline = strstr(buf, "\r\n; VisibleAreaOutline = 0\r\n");
	CHECK(n < sizeof(buf) && extras && line && fab && outline && extras < line && fab < line && line < outline);
	char dd[300];
	DescribeExtra(Options(), kFixMinimapUnexplored, dd, sizeof(dd));
	CHECK(strstr(dd, "FixMinimapUnexplored: in effect") == dd);
	Options off;
	Sink s4;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", off, s4) == 0);
	DescribeExtra(off, kFixMinimapUnexplored, dd, sizeof(dd));
	CHECK(strcmp(dd, "FixMinimapUnexplored: off: EnableBugfixes = 0 (from the file) switches off every bugfix") == 0);
}

// Ticket 0891 (MC #22209, #22224; D255, D328): [Extras] FixPillageAtOnce, id 46, a bugfix, 1 by default (the owner's
// D328; kApprovedDefaults): in effect by default, off with its own 0 (as stock: a farm's fields keep the look the load
// made) or with EnableBugfixes = 0; a bad value gives the default with one warning; written in the [Extras] block.
void TestFixPillageAtOnce()
{
	Options o;
	CHECK(o.Get(kFixPillageAtOnce) == 1 && o.fromFile[kFixPillageAtOnce] == 0);
	CHECK(FindKey("fixpillageatonce", 16) == kFixPillageAtOnce && FindKey("FixPillageAtOnc", 15) == kCount);
	const Def& d = Definition(kFixPillageAtOnce);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatBugfix && d.needsKey == NULL && d.defaultValue == 1 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL);
	ExtraState e = Extra(o, kFixPillageAtOnce);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixPillageAtOnce);
	Sink s;
	CHECK(P("[Extras]\nFixPillageAtOnce = 0\n", o, s) == 0 && o.Get(kFixPillageAtOnce) == 0 && o.fromFile[kFixPillageAtOnce] == 1);
	e = Extra(o, kFixPillageAtOnce);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixPillageAtOnce);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o1, s1) == 0 && o1.Get(kFixPillageAtOnce) == 1);
	e = Extra(o1, kFixPillageAtOnce);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixPillageAtOnce = 2\n", o2, s2) == 1 && o2.Get(kFixPillageAtOnce) == 1 &&
	      o2.fromFile[kFixPillageAtOnce] == 0);
	CHECK(s2.Has("line 2: FixPillageAtOnce = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* line = strstr(buf, "\r\n; FixPillageAtOnce = 1\r\n");
	CHECK(n < sizeof(buf) && extras && line && extras < line);
}

// Ticket 5159 (D255, D169/D170): [Extras] FixHitlessCityStrike, id 53, a bugfix, 1 by default (kApprovedDefaults): in
// effect by default, off with its own 0 (as stock: a hitless city attack holds to the 12 s limit) or with
// EnableBugfixes = 0; a bad value gives the default with one warning; written in the [Extras] block after
// FixPillageAtOnce, the bugfix before it.
void TestFixHitlessCityStrike()
{
	Options o;
	CHECK(kFixHitlessCityStrike == 53 && kRoadConnectionAnyOwner == 52 && kCount == 76);
	CHECK(o.Get(kFixHitlessCityStrike) == 1 && o.fromFile[kFixHitlessCityStrike] == 0);
	CHECK(FindKey("fixhitlesscitystrike", 20) == kFixHitlessCityStrike && FindKey("FixHitlessCityStrik", 19) == kCount &&
	      FindKey("FixHitlessCityStrikes", 21) == kCount);
	const Def& d = Definition(kFixHitlessCityStrike);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "FixHitlessCityStrike") == 0 && d.category == kCatBugfix &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL);
	ExtraState e = Extra(o, kFixHitlessCityStrike);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixHitlessCityStrike);
	Sink s;
	CHECK(P("[Extras]\nFixHitlessCityStrike = 0\n", o, s) == 0 && o.Get(kFixHitlessCityStrike) == 0 &&
	      o.fromFile[kFixHitlessCityStrike] == 1);
	e = Extra(o, kFixHitlessCityStrike);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixHitlessCityStrike);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o1, s1) == 0 && o1.Get(kFixHitlessCityStrike) == 1);
	e = Extra(o1, kFixHitlessCityStrike);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixHitlessCityStrike = 2\n", o2, s2) == 1 && o2.Get(kFixHitlessCityStrike) == 1 &&
	      o2.fromFile[kFixHitlessCityStrike] == 0);
	CHECK(s2.Has("line 2: FixHitlessCityStrike = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* pillage = strstr(buf, "\r\n; FixPillageAtOnce = 1\r\n");
	const char* line = strstr(buf, "\r\n; FixHitlessCityStrike = 1\r\n");
	CHECK(n < sizeof(buf) && extras && pillage && line && extras < pillage && pillage < line);
}

// Ticket 5175 (fork #45, D255, D169): [Extras] FixFieldsOverRoads, id 54, a bugfix, 1 by default (kApprovedDefaults): in
// effect by default, off with its own 0 (as stock VP: the rice paddies cover the roads) or with EnableBugfixes = 0; a bad
// value gives the default with one warning; written in the [Extras] block after FixHitlessCityStrike.
void TestFixFieldsOverRoads()
{
	Options o;
	CHECK(kFixFieldsOverRoads == 54 && kFixHitlessCityStrike == 53 && kCount == 76);
	CHECK(o.Get(kFixFieldsOverRoads) == 1 && o.fromFile[kFixFieldsOverRoads] == 0);
	CHECK(FindKey("fixfieldsoverroads", 18) == kFixFieldsOverRoads && FindKey("FixFieldsOverRoad", 17) == kCount &&
	      FindKey("FixFieldsOverRoadss", 19) == kCount);
	const Def& d = Definition(kFixFieldsOverRoads);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "FixFieldsOverRoads") == 0 && d.category == kCatBugfix &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL);
	ExtraState e = Extra(o, kFixFieldsOverRoads);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixFieldsOverRoads);
	Sink s;
	CHECK(P("[Extras]\nFixFieldsOverRoads = 0\n", o, s) == 0 && o.Get(kFixFieldsOverRoads) == 0 &&
	      o.fromFile[kFixFieldsOverRoads] == 1);
	e = Extra(o, kFixFieldsOverRoads);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixFieldsOverRoads);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o1, s1) == 0 && o1.Get(kFixFieldsOverRoads) == 1);
	e = Extra(o1, kFixFieldsOverRoads);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixFieldsOverRoads = 2\n", o2, s2) == 1 && o2.Get(kFixFieldsOverRoads) == 1 &&
	      o2.fromFile[kFixFieldsOverRoads] == 0);
	CHECK(s2.Has("line 2: FixFieldsOverRoads = 2: not a whole number from 0 to 1; the default 1 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* hitless = strstr(buf, "\r\n; FixHitlessCityStrike = 1\r\n");
	const char* line = strstr(buf, "\r\n; FixFieldsOverRoads = 1\r\n");
	CHECK(n < sizeof(buf) && extras && hitless && line && extras < hitless && hitless < line);
}

// Ticket 5872 (K89, D255): [Extras] FixWallBuffers, id 66, a bugfix, 1 by default since ticket 5899 (D432, the owner,
// 2026-12-21; kApprovedDefaults; 0 before). In effect by default, off with its own 0 (as the game) or with
// EnableBugfixes = 0; a bad value gives the default with one warning; read at each end of a game (group D); written in the
// [Extras] block after FixFieldsOverRoads and before the visual additions.
void TestFixWallBuffers()
{
	Options o;
	CHECK(kFixWallBuffers == 66 && kCount == 76);
	CHECK(o.Get(kFixWallBuffers) == 1 && o.fromFile[kFixWallBuffers] == 0);
	CHECK(FindKey("fixwallbuffers", 14) == kFixWallBuffers && FindKey("FixWallBuffer", 13) == kCount &&
	      FindKey("FixWallBufferss", 15) == kCount);
	const Def& d = Definition(kFixWallBuffers);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "FixWallBuffers") == 0 && d.category == kCatBugfix &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL && d.live == kLiveNextLoad &&
	      d.multiplayer == kMpPictureOnly);
	ExtraState e = Extra(o, kFixWallBuffers);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixWallBuffers);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nFixWallBuffers = 0\n", o0, s0) == 0 && o0.Get(kFixWallBuffers) == 0 && o0.fromFile[kFixWallBuffers] == 1);
	e = Extra(o0, kFixWallBuffers);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixWallBuffers);
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", oc, sc) == 0 && oc.Get(kFixWallBuffers) == 1);
	e = Extra(oc, kFixWallBuffers);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixWallBuffers = 2\n", o2, s2) == 1 && o2.Get(kFixWallBuffers) == 1 && o2.fromFile[kFixWallBuffers] == 0);
	CHECK(s2.Has("line 2: FixWallBuffers = 2: not a whole number from 0 to 1; the default 1 is used"));
	// ticket 5899 (D432): an update from a build with the default 0. A file without the key (0.1b9h2 and earlier wrote it
	// commented out, as every default line) takes the new default 1; a line the player wrote keeps its value, 0 included;
	// a commented line counts as no line
	{
		Options ou;
		Sink su;
		CHECK(P("[Extras]\r\nEnableBugfixes = 1\r\nFixFieldsOverRoads = 1\r\n", ou, su) == 0 && ou.Get(kFixWallBuffers) == 1 &&
		      ou.fromFile[kFixWallBuffers] == 0 && Extra(ou, kFixWallBuffers).on);
		CHECK(P("[Extras]\r\n; FixWallBuffers = 0\r\n", ou, su) == 0 && ou.Get(kFixWallBuffers) == 1 &&
		      ou.fromFile[kFixWallBuffers] == 0 && Extra(ou, kFixWallBuffers).on);
		CHECK(P("[Extras]\r\nFixWallBuffers = 0\r\n", ou, su) == 0 && ou.Get(kFixWallBuffers) == 0 &&
		      ou.fromFile[kFixWallBuffers] == 1 && !Extra(ou, kFixWallBuffers).on);
		CHECK(P("[Extras]\r\nFixWallBuffers = 1\r\n", ou, su) == 0 && ou.Get(kFixWallBuffers) == 1 &&
		      ou.fromFile[kFixWallBuffers] == 1 && Extra(ou, kFixWallBuffers).on);
		CHECK(su.text[0] == 0);
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* fields = strstr(buf, "\r\n; FixFieldsOverRoads = 1\r\n");
	const char* line = strstr(buf, "\r\n; FixWallBuffers = 1\r\n");   // 0 until ticket 5899 (D432)
	const char* visual = strstr(buf, "\r\n; AirInterceptPatrol = 0\r\n");
	const char* help = fields ? strstr(fields, "\r\n;   1 = on (the default): the walls are given back at the end of "
	                                           "each game\r\n;       (also needs EnableBugfixes = 1).\r\n;   0 = off: as the game.\r\n") : NULL;
	const char* old = fields ? strstr(fields, "\r\n;   0 = off (the default): as the game.\r\n") : NULL;   // the old line
	CHECK(n < sizeof(buf) && fields && line && visual && fields < line && line < visual && help && fields < help &&
	      help < line && (old == NULL || old > line));
	Options ob;
	Sink sb;
	CHECK(Parse(buf, n, ob, Collect, &sb) == 0 && ob.Get(kFixWallBuffers) == 1 && ob.fromFile[kFixWallBuffers] == 0);
}

// Ticket 5874 (D255): [Extras] FixMusicKeptSound, id 67, a bugfix, 1 by default since ticket 5905 (D433, the owner,
// 2026-12-21; kApprovedDefaults; 0 before). In effect by default, off with its own 0 (as the game) or with
// EnableBugfixes = 0; a bad value gives the default with one warning; group A since ticket 5924 (E before); written in
// the [Extras] block after FixWallBuffers and before the visual additions.
void TestFixMusicKeptSound()
{
	Options o;
	CHECK(kFixMusicKeptSound == 67 && kFixWallBuffers == 66 && kCount == 76);
	CHECK(o.Get(kFixMusicKeptSound) == 1 && o.fromFile[kFixMusicKeptSound] == 0);
	CHECK(FindKey("fixmusickeptsound", 17) == kFixMusicKeptSound && FindKey("FixMusicKeptSoun", 16) == kCount &&
	      FindKey("FixMusicKeptSounds", 18) == kCount);
	const Def& d = Definition(kFixMusicKeptSound);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "FixMusicKeptSound") == 0 && d.category == kCatBugfix &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 1 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL && d.live == kLiveAtOnce &&
	      strstr(d.help, "A change counts at once.") != NULL && d.multiplayer == kMpPictureOnly);
	ExtraState e = Extra(o, kFixMusicKeptSound);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixMusicKeptSound);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nFixMusicKeptSound = 0\n", o0, s0) == 0 && o0.Get(kFixMusicKeptSound) == 0 &&
	      o0.fromFile[kFixMusicKeptSound] == 1);
	e = Extra(o0, kFixMusicKeptSound);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixMusicKeptSound);
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", oc, sc) == 0 && oc.Get(kFixMusicKeptSound) == 1);
	e = Extra(oc, kFixMusicKeptSound);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixMusicKeptSound = 2\n", o2, s2) == 1 && o2.Get(kFixMusicKeptSound) == 1 &&
	      o2.fromFile[kFixMusicKeptSound] == 0);
	CHECK(s2.Has("line 2: FixMusicKeptSound = 2: not a whole number from 0 to 1; the default 1 is used"));
	// ticket 5905 (D433): an update from a build with the default 0. A file without the key (0.1b9h3 and earlier did not
	// know it; 5874's builds wrote it commented out, as every default line) takes the new default 1; a line the player
	// wrote keeps its value, 0 included; a commented line counts as no line
	{
		Options ou;
		Sink su;
		CHECK(P("[Extras]\r\nEnableBugfixes = 1\r\nFixWallBuffers = 1\r\n", ou, su) == 0 && ou.Get(kFixMusicKeptSound) == 1 &&
		      ou.fromFile[kFixMusicKeptSound] == 0 && Extra(ou, kFixMusicKeptSound).on);
		CHECK(P("[Extras]\r\n; FixMusicKeptSound = 0\r\n", ou, su) == 0 && ou.Get(kFixMusicKeptSound) == 1 &&
		      ou.fromFile[kFixMusicKeptSound] == 0 && Extra(ou, kFixMusicKeptSound).on);
		CHECK(P("[Extras]\r\nFixMusicKeptSound = 0\r\n", ou, su) == 0 && ou.Get(kFixMusicKeptSound) == 0 &&
		      ou.fromFile[kFixMusicKeptSound] == 1 && !Extra(ou, kFixMusicKeptSound).on);
		CHECK(P("[Extras]\r\nFixMusicKeptSound = 1\r\n", ou, su) == 0 && ou.Get(kFixMusicKeptSound) == 1 &&
		      ou.fromFile[kFixMusicKeptSound] == 1 && Extra(ou, kFixMusicKeptSound).on);
		CHECK(su.text[0] == 0);
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* walls = strstr(buf, "\r\n; FixWallBuffers = 1\r\n");   // 0 until ticket 5899 (D432)
	const char* line = strstr(buf, "\r\n; FixMusicKeptSound = 1\r\n");   // 0 until ticket 5905 (D433)
	const char* visual = strstr(buf, "\r\n; AirInterceptPatrol = 0\r\n");
	const char* help = walls ? strstr(walls, "\r\n;   1 = on (the default): the music forgets the song it let go\r\n;       "
	                                         "(also needs EnableBugfixes = 1).\r\n;   0 = off: as the game.\r\n") : NULL;
	const char* old = walls ? strstr(walls, "\r\n;   0 = off (the default): as the game.\r\n") : NULL;   // the old line
	CHECK(n < sizeof(buf) && walls && line && visual && walls < line && line < visual && help && walls < help &&
	      help < line && (old == NULL || old > line));
	Options ob;
	Sink sb;
	CHECK(Parse(buf, n, ob, Collect, &sb) == 0 && ob.Get(kFixMusicKeptSound) == 1 && ob.fromFile[kFixMusicKeptSound] == 0);
}

// Ticket 5213 (epic 0455 X9, D169/D170): [Extras] ExperimentBriefMovement, id 55, a visual addition, 0 by default: off
// under the defaults (by the visual switch), on with the switch and its own 1, off with its own 0 or with the switch 0;
// a bad value gives the default with one warning; written in the [Extras] block after AirAnimationMaxSeconds and before
// the road options' block.
void TestExperimentBriefMovement()
{
	Options o;
	CHECK(kExperimentBriefMovement == 55 && kFixFieldsOverRoads == 54 && kCount == 76);
	CHECK(o.Get(kExperimentBriefMovement) == 0 && o.fromFile[kExperimentBriefMovement] == 0);
	CHECK(FindKey("experimentbriefmovement", 23) == kExperimentBriefMovement && FindKey("ExperimentBriefMovemen", 22) == kCount &&
	      FindKey("ExperimentBriefMovements", 24) == kCount);
	const Def& d = Definition(kExperimentBriefMovement);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "ExperimentBriefMovement") == 0 && d.category == kCatVisual &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL);
	ExtraState e = Extra(o, kExperimentBriefMovement);
	CHECK(!e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nExperimentBriefMovement = 1\n", o1, s1) == 0 &&
	      o1.Get(kExperimentBriefMovement) == 1 && o1.fromFile[kExperimentBriefMovement] == 1);
	e = Extra(o1, kExperimentBriefMovement);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kExperimentBriefMovement);
	static char line[512];
	DescribeExtra(o1, kExperimentBriefMovement, line, sizeof(line));
	CHECK(strncmp(line, "ExperimentBriefMovement: in effect (ExperimentBriefMovement = 1 from the file", 77) == 0);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nExperimentBriefMovement = 0\n", o0, s0) == 0);
	e = Extra(o0, kExperimentBriefMovement);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kExperimentBriefMovement);
	Options o3;
	Sink s3;
	CHECK(P("[Extras]\nEnableVisualAdditions = 0\nExperimentBriefMovement = 1\n", o3, s3) == 0 &&
	      o3.Get(kExperimentBriefMovement) == 1);
	e = Extra(o3, kExperimentBriefMovement);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	const char* bad[] = {"2", "-1", "0.5", "yes", ""};
	for (int i = 0; i < 5; ++i)
	{
		Options o2;
		Sink s2;
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nExperimentBriefMovement = %s\n", bad[i]);
		CHECK(P(text, o2, s2) == 1 && o2.Get(kExperimentBriefMovement) == 0 && o2.fromFile[kExperimentBriefMovement] == 0);
	}
	Options o4;
	Sink s4;
	CHECK(P("[Extras]\nExperimentBriefMovement = 2\n", o4, s4) == 1);
	CHECK(s4.Has("line 2: ExperimentBriefMovement = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* air = strstr(buf, "\r\n; AirAnimationMaxSeconds = 0\r\n");
	const char* own = strstr(buf, "\r\n; ExperimentBriefMovement = 0\r\n");
	const char* roads = strstr(buf, "\r\n; RoadLayout = 0\r\n");   // the road options keep their own block at the end
	CHECK(n < sizeof(buf) && extras && air && own && roads && extras < air && air < own && own < roads);
}

// Ticket 5260 (K60, fork #53, D255): [Compatibility] ProtonDescriptorHeapOff, id 56, default 1 (D384), not an extra; a bad
// value gives the default with one warning; its own [Compatibility] block in the default file after [Logs] and before
// [Shell]. Ticket 5270: 0-2 (2 = NVIDIA only); its help's value lines cover 0, 1 and 2 (radio buttons on the installer's page).
void TestProtonDescriptorHeapOff()
{
	Options o;
	CHECK(kProtonDescriptorHeapOff == 56 && kExperimentBriefMovement == 55 && kCount == 76);
	CHECK(o.ProtonDescriptorHeapOff() == 1 && o.Get(kProtonDescriptorHeapOff) == 1 && o.fromFile[kProtonDescriptorHeapOff] == 0);
	CHECK(FindKey("protondescriptorheapoff", 23) == kProtonDescriptorHeapOff && FindKey("ProtonDescriptorHeapOf", 22) == kCount &&
	      FindKey("ProtonDescriptorHeapOffs", 24) == kCount);
	const Def& d = Definition(kProtonDescriptorHeapOff);
	CHECK(strcmp(d.section, "Compatibility") == 0 && strcmp(d.key, "ProtonDescriptorHeapOff") == 0 && d.category == kCatNone &&
	      d.needsKey == NULL && d.type == kTypeInt && d.defaultValue == 1 && d.minValue == 0 && d.maxValue == 2 && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL);
	CHECK(Extra(o, kProtonDescriptorHeapOff).why == kExtraNotAnExtra);
	for (int v = 0; v <= 2; ++v)   // ticket 5270: 2 = NVIDIA only
	{
		char text[96];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Compatibility]\nProtonDescriptorHeapOff = %d\n", v);
		Options g;
		Sink sg;
		CHECK(P(text, g, sg) == 0 && g.ProtonDescriptorHeapOff() == v && g.fromFile[kProtonDescriptorHeapOff] == 1);
	}
	const char* bad[] = {"3", "-1", "0.5", "yes", ""};
	for (int i = 0; i < 5; ++i)
	{
		Options g;
		Sink sb;
		char text[96];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Compatibility]\nProtonDescriptorHeapOff = %s\n", bad[i]);
		CHECK(P(text, g, sb) == 1 && g.ProtonDescriptorHeapOff() == 1 && g.fromFile[kProtonDescriptorHeapOff] == 0);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Compatibility]\nProtonDescriptorHeapOff = 3\n", g, sb) == 1 &&
		      sb.Has("line 2: ProtonDescriptorHeapOff = 3: not a whole number from 0 to 2; the default 1 is used"));
	}
	{
		Options g;
		Sink sb;   // outside its home section: honoured with a warning (the file's rule)
		CHECK(P("[Proxy]\nProtonDescriptorHeapOff = 0\n", g, sb) == 1 && g.ProtonDescriptorHeapOff() == 0 &&
		      sb.Has("ProtonDescriptorHeapOff belongs in [Compatibility], not [Proxy]"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* logs = strstr(buf, "\r\n[Logs]\r\n");
	const char* comp = strstr(buf, "\r\n[Compatibility]\r\n");
	const char* own = strstr(buf, "\r\n; ProtonDescriptorHeapOff = 1\r\n");
	const char* sh = strstr(buf, "\r\n[Shell]\r\n");
	CHECK(n < sizeof(buf) && logs && comp && own && sh && logs < comp && comp < own && own < sh);
	CHECK(comp && strstr(comp + 1, "\r\n[Compatibility]\r\n") == NULL);   // one [Compatibility] block
	CHECK(strstr(buf, "\r\n;   1 = on (default): the server gets dxvk.enableDescriptorHeap = False.\r\n"
	                  ";   2 = only with an NVIDIA graphics card: AMD and Intel cards keep DXVK's own choice.\r\n"
	                  ";   0 = off: the server uses DXVK's own choice.\r\n; ProtonDescriptorHeapOff = 1\r\n") != NULL);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.ProtonDescriptorHeapOff() == 1 &&
	      back.fromFile[kProtonDescriptorHeapOff] == 0);
}

// Ticket 5242 (fork #18, D255): [Performance] PlotYieldsOneCrossing, id 57, 0 (the default until the owner's
// word at the merge, MC #31943) or 1; everything else gives the default with one warning; written in the [Performance]
// block as "= 0".
void TestPlotYieldsOneCrossing()
{
	Options o;
	CHECK(o.PlotYieldsOneCrossing() == 0 && o.fromFile[kPlotYieldsOneCrossing] == 0);
	CHECK(kPlotYieldsOneCrossing == 57 && kProtonDescriptorHeapOff == 56 && kCount == 76);
	const Def& d = Definition(kPlotYieldsOneCrossing);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && strcmp(d.section, "Performance") == 0 &&
	      strcmp(d.key, "PlotYieldsOneCrossing") == 0 && d.category == kCatNone && d.needsKey == NULL && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0);
	CHECK(FindKey("plotyieldsonecrossing", 21) == kPlotYieldsOneCrossing && FindKey("PlotYieldsOneCrossin", 20) == kCount);
	Sink s;
	CHECK(P("[Performance]\nPlotYieldsOneCrossing = 0\n", o, s) == 0 && o.PlotYieldsOneCrossing() == 0 &&
	      o.fromFile[kPlotYieldsOneCrossing] == 1);
	Options o1;
	Sink s1;
	CHECK(P("[Performance]\nPlotYieldsOneCrossing = 1\n", o1, s1) == 0 && o1.PlotYieldsOneCrossing() == 1 &&
	      o1.fromFile[kPlotYieldsOneCrossing] == 1);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		Options ob;
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nPlotYieldsOneCrossing = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, ob, sb);
		const bool ok = n == 1 && ob.PlotYieldsOneCrossing() == 0 && ob.fromFile[kPlotYieldsOneCrossing] == 0;
		if (!ok)
			printf("  PlotYieldsOneCrossing bad value '%s': %u warnings, value %d: %s", bad[i], n, ob.PlotYieldsOneCrossing(),
			       sb.text);
		CHECK(ok);
	}
	Options o3;
	Sink s3;
	CHECK(P("[Performance]\nPlotYieldsOneCrossing = 2\n", o3, s3) == 1);
	CHECK(s3.Has("line 2: PlotYieldsOneCrossing = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* perf = strstr(buf, "\r\n[Performance]\r\n");
	const char* own = strstr(buf, "\r\n; PlotYieldsOneCrossing = 0\r\n");
	CHECK(n < sizeof(buf) && perf && own && perf < own);
	Options o4;
	Sink s4;
	CHECK(Parse(buf, n, o4, Collect, &s4) == 0 && o4.PlotYieldsOneCrossing() == 0 && o4.fromFile[kPlotYieldsOneCrossing] == 0);
}

// Ticket 5605 (fork #90): [Performance] LeanLuaCrossing, id 69, 0 (the default until the grade A series and the identity
// checks, MC #44183) or 1; everything else gives the default with one warning; written in the [Performance] block as
// "= 0".
void TestLeanLuaCrossing()
{
	Options o;
	CHECK(o.LeanLuaCrossing() == 0 && o.fromFile[kLeanLuaCrossing] == 0);
	CHECK(kLeanLuaCrossing == 69 && kTerrainFactor2Grid == 68 && kCount == 76);
	const Def& d = Definition(kLeanLuaCrossing);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && strcmp(d.section, "Performance") == 0 &&
	      strcmp(d.key, "LeanLuaCrossing") == 0 && d.category == kCatNone && d.needsKey == NULL && d.title &&
	      d.title[0] && strlen(d.title) <= 45 && d.testOnly == 0);
	CHECK(FindKey("leanluacrossing", 15) == kLeanLuaCrossing && FindKey("LeanLuaCrossin", 14) == kCount &&
	      FindKey("LeanLuaCrossings", 16) == kCount);
	Sink s;
	CHECK(P("[Performance]\nLeanLuaCrossing = 0\n", o, s) == 0 && o.LeanLuaCrossing() == 0 && o.fromFile[kLeanLuaCrossing] == 1);
	Options o1;
	Sink s1;
	CHECK(P("[Performance]\nLeanLuaCrossing = 1\n", o1, s1) == 0 && o1.LeanLuaCrossing() == 1 &&
	      o1.fromFile[kLeanLuaCrossing] == 1);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		Options ob;
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\nLeanLuaCrossing = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, ob, sb);
		const bool ok = n == 1 && ob.LeanLuaCrossing() == 0 && ob.fromFile[kLeanLuaCrossing] == 0;
		if (!ok)
			printf("  LeanLuaCrossing bad value '%s': %u warnings, value %d: %s", bad[i], n, ob.LeanLuaCrossing(), sb.text);
		CHECK(ok);
	}
	Options o3;
	Sink s3;
	CHECK(P("[Performance]\nLeanLuaCrossing = 2\n", o3, s3) == 1);
	CHECK(s3.Has("line 2: LeanLuaCrossing = 2: not a whole number from 0 to 1; the default 0 is used"));
	Options o5;  // the key in another section: one warning naming its section, read anyway (the parser's rule)
	Sink s5;
	CHECK(P("[Proxy]\nLeanLuaCrossing = 1\n", o5, s5) == 1 && o5.LeanLuaCrossing() == 1 &&
	      s5.Has("line 2: LeanLuaCrossing belongs in [Performance], not [Proxy]; it is read anyway"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* perf = strstr(buf, "\r\n[Performance]\r\n");
	const char* own = strstr(buf, "\r\n; LeanLuaCrossing = 0\r\n");
	CHECK(n < sizeof(buf) && perf && own && perf < own);
	Options o4;
	Sink s4;
	CHECK(Parse(buf, n, o4, Collect, &s4) == 0 && o4.LeanLuaCrossing() == 0 && o4.fromFile[kLeanLuaCrossing] == 0);
}

// Ticket 6046 (epic 5393): [Multiplayer] SyncCheck, id 75, 0 (default) or 1, from the next start, one value on every machine;
// everything else gives the default with one warning. The one key of [Multiplayer], whose block stands between [Memory] and
// [Shell]; its help says what every player needs and that the checks do not cover everything.
void TestSyncCheck()
{
	Options o;
	CHECK(o.SyncCheck() == 0 && o.fromFile[kSyncCheck] == 0);
	CHECK(kSyncCheck == 75 && kBakeFreshFirst == 74 && kCount == 76);
	const Def& d = Definition(kSyncCheck);
	CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && strcmp(d.section, "Multiplayer") == 0 &&
	      strcmp(d.key, "SyncCheck") == 0 && d.category == kCatNone && d.needsKey == NULL && d.title && d.title[0] &&
	      strlen(d.title) <= 45 && d.testOnly == 0);
	CHECK(d.live == kLiveNextStart && d.multiplayer == kMpMustMatch);
	CHECK(strstr(d.help, "Every player needs the same VP64 build and this option on") != NULL &&
	      strstr(d.help, "are taken from the player they belong to. After such a repair the games may\nstill differ in other values. "
	                     "The checks do not cover everything; gold, for example, is not\namong the values they compare.\n") != NULL);
	for (int i = 0; i < kCount; ++i)
		if (i != kSyncCheck) CHECK(strcmp(Definition((Id)i).section, "Multiplayer") != 0);
	CHECK(FindKey("synccheck", 9) == kSyncCheck && FindKey("SyncChec", 8) == kCount && FindKey("SyncChecks", 10) == kCount);
	Sink s;
	CHECK(P("[Multiplayer]\nSyncCheck = 0\n", o, s) == 0 && o.SyncCheck() == 0 && o.fromFile[kSyncCheck] == 1);
	Options o1;
	Sink s1;
	CHECK(P("[multiplayer]\nSyncCheck = 1\n", o1, s1) == 0 && o1.SyncCheck() == 1 && o1.fromFile[kSyncCheck] == 1);
	const char* bad[] = {"2", "-1", "on", "off", "yes", "1.0", ""};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		Options ob;
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Multiplayer]\nSyncCheck = %s\n", bad[i]);
		Sink sb;
		const unsigned n = P(text, ob, sb);
		const bool ok = n == 1 && ob.SyncCheck() == 0 && ob.fromFile[kSyncCheck] == 0;
		if (!ok) printf("  SyncCheck bad value '%s': %u warnings, value %d: %s", bad[i], n, ob.SyncCheck(), sb.text);
		CHECK(ok);
	}
	Options o3;
	Sink s3;
	CHECK(P("[Multiplayer]\nSyncCheck = 2\n", o3, s3) == 1);
	CHECK(s3.Has("line 2: SyncCheck = 2: not a whole number from 0 to 1; the default 0 is used"));
	Options o5;
	Sink s5;
	CHECK(P("[Proxy]\nSyncCheck = 1\n", o5, s5) == 1 && o5.SyncCheck() == 1 &&
	      s5.Has("line 2: SyncCheck belongs in [Multiplayer], not [Proxy]; it is read anyway"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* memory = strstr(buf, "\r\n[Memory]\r\n");
	const char* own = strstr(buf, "\r\n[Multiplayer]\r\n");
	const char* line = strstr(buf, "\r\n; SyncCheck = 0\r\n");
	const char* shell = strstr(buf, "\r\n[Shell]\r\n");
	CHECK(n < sizeof(buf) && memory && own && line && shell && memory < own && own < line && line < shell);
	Options o4;
	Sink s4;
	CHECK(Parse(buf, n, o4, Collect, &s4) == 0 && o4.SyncCheck() == 0 && o4.fromFile[kSyncCheck] == 0);
}

// Ticket 5645 (epic 5628, D420, D255): the five keys of the port of the build "VP64 Multithreaded AI", ids 70-74 under
// [Performance]: each 0 by default, 0 or 1, experimental by its title and its help, which names the build's author.
void TestMtAiKeys()
{
	struct Row
	{
		Id id;
		int number;
		const char* key;
		int live;
	};
	const Row rows[] = {{kSaveWriteBlocks, 70, "SaveWriteBlocks", kLiveNextStart},
	                    {kBackgroundAutosave, 71, "BackgroundAutosave", kLiveNextStart},
	                    {kAutosaveBufferReuse, 72, "AutosaveBufferReuse", kLiveNextStart},
	                    {kEndTurnQuickTick, 73, "EndTurnQuickTick", kLiveAtOnce},
	                    {kBakeFreshFirst, 74, "BakeFreshFirst", kLiveNextStart}};
	CHECK(kCount == 76);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	CHECK(n < sizeof(buf));
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
	{
		const Row& r = rows[i];
		const Def& d = Definition(r.id);
		CHECK((int)r.id == r.number && strcmp(d.key, r.key) == 0 && strcmp(d.section, "Performance") == 0);
		CHECK(d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.category == kCatNone && d.needsKey == NULL &&
		      d.testOnly == 0 && d.live == r.live && d.multiplayer == kMpPictureOnly);
		CHECK(d.title && strlen(d.title) <= 45 && strstr(d.title, "(experimental)") != NULL);
		CHECK(strncmp(d.help, "Experimental.", 13) == 0 && strstr(d.help, "dapted from") != NULL &&
		      strstr(d.help, "OberjarlMagnus's build \"VP64 Multithreaded AI\"") != NULL);
		char text[128];
		Options o;
		Sink s;
		CHECK(o.Get(r.id) == 0);
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\n%s = 1\n", r.key);
		CHECK(P(text, o, s) == 0 && o.Get(r.id) == 1 && o.fromFile[r.id] == 1);
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Performance]\n%s = 2\n", r.key);
		Options o2;
		Sink s2;
		CHECK(P(text, o2, s2) == 1 && o2.Get(r.id) == 0 && o2.fromFile[r.id] == 0);
		_snprintf_s(text, sizeof(text), _TRUNCATE, "\r\n; %s = 0\r\n", r.key);
		CHECK(strstr(buf, text) != NULL);
	}
	Options a;
	Sink sa;
	CHECK(P("[Performance]\nSaveWriteBlocks = 1\nBackgroundAutosave = 0\nAutosaveBufferReuse = 1\nEndTurnQuickTick = 0\n"
	        "BakeFreshFirst = 1\n", a, sa) == 0 &&
	      a.SaveWriteBlocks() == 1 && a.BackgroundAutosave() == 0 && a.AutosaveBufferReuse() == 1 &&
	      a.EndTurnQuickTick() == 0 && a.BakeFreshFirst() == 1);
}

// Ticket 4987 (epic 0455 X6c): [Extras] AirRebaseFlight, id 47, a visual addition, 0 by default: off under the defaults
// (by the visual switch), on with the switch and its own 1, off with its own 0; a bad value gives the default with one
// warning; written in the [Extras] block.
void TestAirRebaseFlight()
{
	Options o;
	CHECK(o.Get(kAirRebaseFlight) == 0 && o.fromFile[kAirRebaseFlight] == 0);
	CHECK(FindKey("airrebaseflight", 15) == kAirRebaseFlight && FindKey("AirRebaseFligh", 14) == kCount);
	const Def& d = Definition(kAirRebaseFlight);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL);
	ExtraState e = Extra(o, kAirRebaseFlight);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nAirRebaseFlight = 1\n", o1, s1) == 0 && o1.Get(kAirRebaseFlight) == 1 &&
	      o1.fromFile[kAirRebaseFlight] == 1);
	e = Extra(o1, kAirRebaseFlight);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kAirRebaseFlight);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nAirRebaseFlight = 0\n", o0, s0) == 0);
	e = Extra(o0, kAirRebaseFlight);
	CHECK(!e.on && e.why == kExtraFlagOff && e.decidedBy == kAirRebaseFlight);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nAirRebaseFlight = 2\n", o2, s2) == 1 && o2.Get(kAirRebaseFlight) == 0 && o2.fromFile[kAirRebaseFlight] == 0);
	CHECK(s2.Has("line 2: AirRebaseFlight = 2: not a whole number from 0 to 1; the default 0 is used"));
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* line = strstr(buf, "\r\n; AirRebaseFlight = 0\r\n");
	CHECK(n < sizeof(buf) && extras && line && extras < line);
}

// Ticket 4989 (epic 0455 X8): [Extras] AircraftDamageSmoke, id 60, a visual addition, 0 by default: off under the
// defaults (by the visual switch), on with the switch and its own 1, off with its own 0; a bad value gives the default
// with one warning; written in the [Extras] block after AirRebaseFlight and before the road options.
void TestAircraftDamageSmoke()
{
	Options o;
	CHECK(kAircraftDamageSmoke == 60 && kFreeTerrainReserve == 59 && kCount == 76);
	CHECK(o.Get(kAircraftDamageSmoke) == 0 && o.fromFile[kAircraftDamageSmoke] == 0);
	CHECK(FindKey("aircraftdamagesmoke", 19) == kAircraftDamageSmoke && FindKey("AircraftDamageSmok", 18) == kCount &&
	      FindKey("AircraftDamageSmokes", 20) == kCount);
	const Def& d = Definition(kAircraftDamageSmoke);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL && strstr(d.help, "Needs ServerUnits = 1 and ServerCombat = 1") != NULL);
	ExtraState e = Extra(o, kAircraftDamageSmoke);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nAircraftDamageSmoke = 1\n", o1, s1) == 0 &&
	      o1.Get(kAircraftDamageSmoke) == 1 && o1.fromFile[kAircraftDamageSmoke] == 1);
	e = Extra(o1, kAircraftDamageSmoke);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kAircraftDamageSmoke);
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableVisualAdditions = 0\nAircraftDamageSmoke = 1\n", oc, sc) == 0);
	e = Extra(oc, kAircraftDamageSmoke);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nAircraftDamageSmoke = 0\n", o0, s0) == 0);
	e = Extra(o0, kAircraftDamageSmoke);
	CHECK(!e.on && e.why == kExtraFlagOff && e.decidedBy == kAircraftDamageSmoke);
	const char* bad[] = {"2", "-1", "yes", "", "0.5"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nAircraftDamageSmoke = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.Get(kAircraftDamageSmoke) == 0 && g.fromFile[kAircraftDamageSmoke] == 0;
		if (!ok) printf("  AircraftDamageSmoke bad value '%s': %u warnings: %s", bad[i], n, sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nAircraftDamageSmoke = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: AircraftDamageSmoke = 2: not a whole number from 0 to 1; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* arf = strstr(buf, "\r\n; AirRebaseFlight = 0\r\n");
	const char* line = strstr(buf, "\r\n; AircraftDamageSmoke = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < sizeof(buf) && extras && arf && line && road && extras < arf && arf < line && line < road);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.Get(kAircraftDamageSmoke) == 0 &&
	      back.fromFile[kAircraftDamageSmoke] == 0);
}

// Ticket 5512 (fork #78): [Extras] WonderPlacement, id 61, a visual addition, 0 by default: off under the defaults (by the
// visual switch), on with the switch and its own 1, off with its own 0; a bad value gives the default with one warning;
// written in the [Extras] block after AircraftDamageSmoke and before the road options.
void TestWonderPlacement()
{
	Options o;
	CHECK(kWonderPlacement == 61 && kAircraftDamageSmoke == 60 && kCount == 76);
	CHECK(o.Get(kWonderPlacement) == 0 && o.fromFile[kWonderPlacement] == 0);
	CHECK(FindKey("wonderplacement", 15) == kWonderPlacement && FindKey("WonderPlacemen", 14) == kCount &&
	      FindKey("WonderPlacements", 16) == kCount);
	const Def& d = Definition(kWonderPlacement);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL && strstr(d.help, "Needs ServerCities = 1") != NULL);
	ExtraState e = Extra(o, kWonderPlacement);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nWonderPlacement = 1\n", o1, s1) == 0 && o1.Get(kWonderPlacement) == 1 &&
	      o1.fromFile[kWonderPlacement] == 1);
	e = Extra(o1, kWonderPlacement);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kWonderPlacement);
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableVisualAdditions = 0\nWonderPlacement = 1\n", oc, sc) == 0);
	e = Extra(oc, kWonderPlacement);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nWonderPlacement = 0\n", o0, s0) == 0);
	e = Extra(o0, kWonderPlacement);
	CHECK(!e.on && e.why == kExtraFlagOff && e.decidedBy == kWonderPlacement);
	const char* bad[] = {"2", "-1", "yes", "", "0.5"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nWonderPlacement = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.Get(kWonderPlacement) == 0 && g.fromFile[kWonderPlacement] == 0;
		if (!ok) printf("  WonderPlacement bad value '%s': %u warnings: %s", bad[i], n, sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nWonderPlacement = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: WonderPlacement = 2: not a whole number from 0 to 1; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* smoke = strstr(buf, "\r\n; AircraftDamageSmoke = 0\r\n");
	const char* line = strstr(buf, "\r\n; WonderPlacement = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < sizeof(buf) && extras && smoke && line && road && extras < smoke && smoke < line && line < road);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.Get(kWonderPlacement) == 0 && back.fromFile[kWonderPlacement] == 0);
}

// Ticket 5548 (fork #83's idea): [Extras] WarSongsOnly, id 62, a visual addition (what the player hears), 0 by default until
// the owner decides: off under the defaults (by the visual switch), on with the switch and its own 1, off with its own 0; a
// bad value gives the default with one warning; written in the [Extras] block after WonderPlacement and before the roads.
void TestWarSongsOnly()
{
	Options o;
	CHECK(kWarSongsOnly == 62 && kWonderPlacement == 61 && kCount == 76);
	CHECK(o.Get(kWarSongsOnly) == 0 && o.fromFile[kWarSongsOnly] == 0);
	CHECK(FindKey("warsongsonly", 12) == kWarSongsOnly && FindKey("WarSongsOnl", 11) == kCount &&
	      FindKey("WarSongsOnlyx", 13) == kCount);
	const Def& d = Definition(kWarSongsOnly);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL && strstr(d.help, "also needs EnableVisualAdditions = 1") != NULL);
	ExtraState e = Extra(o, kWarSongsOnly);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nWarSongsOnly = 1\n", o1, s1) == 0 && o1.Get(kWarSongsOnly) == 1 &&
	      o1.fromFile[kWarSongsOnly] == 1);
	e = Extra(o1, kWarSongsOnly);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kWarSongsOnly);
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableVisualAdditions = 0\nWarSongsOnly = 1\n", oc, sc) == 0);
	e = Extra(oc, kWarSongsOnly);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nWarSongsOnly = 0\n", o0, s0) == 0);
	e = Extra(o0, kWarSongsOnly);
	CHECK(!e.on && e.why == kExtraFlagOff && e.decidedBy == kWarSongsOnly);
	const char* bad[] = {"2", "-1", "yes", "", "0.5"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nWarSongsOnly = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.Get(kWarSongsOnly) == 0 && g.fromFile[kWarSongsOnly] == 0;
		if (!ok) printf("  WarSongsOnly bad value '%s': %u warnings: %s", bad[i], n, sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nWarSongsOnly = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: WarSongsOnly = 2: not a whole number from 0 to 1; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* wonder = strstr(buf, "\r\n; WonderPlacement = 0\r\n");
	const char* line = strstr(buf, "\r\n; WarSongsOnly = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < sizeof(buf) && extras && wonder && line && road && extras < wonder && wonder < line && line < road);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.Get(kWarSongsOnly) == 0 && back.fromFile[kWarSongsOnly] == 0);
}

// Ticket 5549 (fork #83's idea): [Extras] LeaderWarThemeAtWar, id 65, a visual addition (what the player hears), 0 by default
// until the owner decides, live group A since ticket 5924 (the music's next poll; E before). Off under the defaults (by the
// visual switch), on
// with the switch and its own 1, off with its own 0; a bad value gives the default with one warning; written in the
// [Extras] block after WarSongsOnly and before the roads.
void TestLeaderWarThemeAtWar()
{
	Options o;
	CHECK(kLeaderWarThemeAtWar == 65 && kLeaderScenesKept == 64 && kCount == 76);
	CHECK(o.Get(kLeaderWarThemeAtWar) == 0 && o.fromFile[kLeaderWarThemeAtWar] == 0);
	CHECK(FindKey("leaderwarthemeatwar", 19) == kLeaderWarThemeAtWar && FindKey("LeaderWarThemeAtWa", 18) == kCount &&
	      FindKey("LeaderWarThemeAtWarx", 20) == kCount);
	const Def& d = Definition(kLeaderWarThemeAtWar);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatVisual && d.needsKey == NULL && d.defaultValue == 0 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL && strstr(d.help, "also needs EnableVisualAdditions = 1") != NULL &&
	      d.live == kLiveAtOnce && d.multiplayer == kMpPictureOnly);
	ExtraState e = Extra(o, kLeaderWarThemeAtWar);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nLeaderWarThemeAtWar = 1\n", o1, s1) == 0 &&
	      o1.Get(kLeaderWarThemeAtWar) == 1 && o1.fromFile[kLeaderWarThemeAtWar] == 1);
	e = Extra(o1, kLeaderWarThemeAtWar);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kLeaderWarThemeAtWar);
	CHECK(!Extra(o1, kWarSongsOnly).on);   // each extra by its own key
	Options oc;
	Sink sc;
	CHECK(P("[Extras]\nEnableVisualAdditions = 0\nLeaderWarThemeAtWar = 1\n", oc, sc) == 0);
	e = Extra(oc, kLeaderWarThemeAtWar);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	Options o0;
	Sink s0;
	CHECK(P("[Extras]\nEnableVisualAdditions = 1\nLeaderWarThemeAtWar = 0\n", o0, s0) == 0);
	e = Extra(o0, kLeaderWarThemeAtWar);
	CHECK(!e.on && e.why == kExtraFlagOff && e.decidedBy == kLeaderWarThemeAtWar);
	const char* bad[] = {"2", "-1", "yes", "", "0.5"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nLeaderWarThemeAtWar = %s\n", bad[i]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.Get(kLeaderWarThemeAtWar) == 0 && g.fromFile[kLeaderWarThemeAtWar] == 0;
		if (!ok) printf("  LeaderWarThemeAtWar bad value '%s': %u warnings: %s", bad[i], n, sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nLeaderWarThemeAtWar = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: LeaderWarThemeAtWar = 2: not a whole number from 0 to 1; the default 0 is used"));
	}
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* songs = strstr(buf, "\r\n; WarSongsOnly = 0\r\n");
	const char* line = strstr(buf, "\r\n; LeaderWarThemeAtWar = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < sizeof(buf) && songs && line && road && songs < line && line < road);
	Options back;
	Sink s4;
	CHECK(Parse(buf, n, back, Collect, &s4) == 0 && back.Get(kLeaderWarThemeAtWar) == 0 &&
	      back.fromFile[kLeaderWarThemeAtWar] == 0);
}

// Ticket 0755 (D255): [Extras] FixSmoothWheel, id 37, a bugfix, 1 by default as the ticket proposes (the owner confirms at
// the merge; kApprovedDefaults): in effect by default, off with its own 0 or with EnableBugfixes = 0; a bad value gives
// the default with one warning; written in the [Extras] block after the other bugfixes and before the visual additions.
void TestFixSmoothWheel()
{
	Options o;
	CHECK(o.Get(kFixSmoothWheel) == 1 && o.fromFile[kFixSmoothWheel] == 0);
	CHECK(FindKey("fixsmoothwheel", 14) == kFixSmoothWheel && FindKey("FixSmoothWhee", 13) == kCount);
	const Def& d = Definition(kFixSmoothWheel);
	CHECK(strcmp(d.section, "Extras") == 0 && d.category == kCatBugfix && d.needsKey == NULL && d.defaultValue == 1 &&
	      d.minValue == 0 && d.maxValue == 1 && d.title && strlen(d.title) <= 45 && d.testOnly == 0 &&
	      d.valueCategory == NULL);
	ExtraState e = Extra(o, kFixSmoothWheel);
	CHECK(e.on && e.value == 1 && e.why == kExtraOn && e.decidedBy == kFixSmoothWheel);
	Sink s;
	CHECK(P("[Extras]\nFixSmoothWheel = 0\n", o, s) == 0 && o.Get(kFixSmoothWheel) == 0 && o.fromFile[kFixSmoothWheel] == 1);
	e = Extra(o, kFixSmoothWheel);
	CHECK(!e.on && e.value == 0 && e.why == kExtraFlagOff && e.decidedBy == kFixSmoothWheel);
	Options o1;
	Sink s1;
	CHECK(P("[Extras]\nEnableBugfixes = 0\n", o1, s1) == 0 && o1.Get(kFixSmoothWheel) == 1);
	e = Extra(o1, kFixSmoothWheel);
	CHECK(!e.on && e.why == kExtraCategoryOff && e.decidedBy == kEnableBugfixes);
	Options o2;
	Sink s2;
	CHECK(P("[Extras]\nFixSmoothWheel = 2\n", o2, s2) == 1 && o2.Get(kFixSmoothWheel) == 1 && o2.fromFile[kFixSmoothWheel] == 0);
	CHECK(s2.Has("line 2: FixSmoothWheel = 2: not a whole number from 0 to 1; the default 1 is used"));
	Options o3;
	Sink s3;
	CHECK(P("[Extras]\nFixSmoothWheel = -1\n", o3, s3) == 1 && o3.Get(kFixSmoothWheel) == 1);
	Options o5;
	Sink s5;   // outside its home section: honoured with a warning
	CHECK(P("[Renderer]\nFixSmoothWheel = 0\n", o5, s5) == 1 && o5.Get(kFixSmoothWheel) == 0);
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* extras = strstr(buf, "\r\n[Extras]\r\n");
	const char* mm = strstr(buf, "\r\n; FixMinimapUnexplored = 1\r\n");
	const char* line = strstr(buf, "\r\n; FixSmoothWheel = 1\r\n");
	const char* outline = strstr(buf, "\r\n; VisibleAreaOutline = 0\r\n");
	CHECK(n < sizeof(buf) && extras && line && mm && outline && extras < mm && mm < line && line < outline);
	CHECK(strstr(buf, "\r\n;   0 = off: as the game does it.\r\n; FixSmoothWheel = 1\r\n") != NULL);
	Options back;
	Sink s6;
	CHECK(Parse(buf, n, back, Collect, &s6) == 0 && back.Get(kFixSmoothWheel) == 1 && back.fromFile[kFixSmoothWheel] == 0);
	char dd[300];
	DescribeExtra(Options(), kFixSmoothWheel, dd, sizeof(dd));
	CHECK(strstr(dd, "FixSmoothWheel: in effect") == dd);
	DescribeExtra(o1, kFixSmoothWheel, dd, sizeof(dd));
	CHECK(strcmp(dd, "FixSmoothWheel: off: EnableBugfixes = 0 (from the file) switches off every bugfix") == 0);
}

// Ticket 0797 (D270, D255; research/05 quick-combat-extra.md 6, 11): [Extras] QuickCombatAnimations, id 42 (41 reserved for
// 0787, MC-B #18619): a visual addition, 0 off (default) / 1 V2; QuickCombatAnimationsState() adds what it works under
// (ServerRenderer, ServerUnits, ServerCombat; no extras, so no needsKey) and gives the one log line; bad values refused
// with one warning; written in the [Extras] block among the visual additions, before the road options.
void TestQuickCombatAnimations()
{
	Options o;
	CHECK(kQuickCombatAnimations == 42 && kDeferAIDiplomacy == 41 && kModelStore == 40 && kCount == 76);
	CHECK(o.QuickCombatAnimations() == 0 && o.Get(kQuickCombatAnimations) == 0 && o.fromFile[kQuickCombatAnimations] == 0);
	const Def& d = Definition(kQuickCombatAnimations);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "QuickCombatAnimations") == 0 && d.type == kTypeInt &&
	      d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.category == kCatVisual && d.needsKey == NULL &&
	      d.title && strcmp(d.title, "Quick combat animations") == 0 && d.testOnly == 0 && d.valueCategory == NULL);
	// the help names what the installer's page and the player need: the switch (the page puts the box under it), the
	// options it works under, the game's Quick Combat
	CHECK(strstr(d.help, "(also needs EnableVisualAdditions = 1)") != NULL && strstr(d.help, "Needs ServerUnits = 1") != NULL &&
	      strstr(d.help, "ServerCombat = 1") != NULL && strstr(d.help, "Quick Combat") != NULL &&
	      strstr(d.help, "  0 = off (default)") != NULL && strstr(d.help, "  1 = on") != NULL);
	CHECK(FindKey("quickcombatanimations", 21) == kQuickCombatAnimations &&
	      FindKey("QUICKCOMBATANIMATIONS", 21) == kQuickCombatAnimations && FindKey("QuickCombatAnimation", 20) == kCount &&
	      FindKey("QuickCombatAnimationss", 22) == kCount && FindKey("QuickCombat", 11) == kCount);
	// the extra's own state (Extra): the switch first, then its own line
	ExtraState e = Extra(o, kQuickCombatAnimations);
	CHECK(!e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	char line[400];
	CHECK(QuickCombatAnimationsState(o, line, sizeof(line)) == 0 &&
	      strcmp(line, "QuickCombatAnimations: off: EnableVisualAdditions = 0 (default) switches off every visual addition") == 0);
	CHECK(QuickCombatAnimationsState(o, NULL, 0) == 0);
	struct Case
	{
		const char* text;
		int value;
		const char* line;
	};
	const Case cases[] = {
		// its own line on, the switch off
		{"[Extras]\nQuickCombatAnimations = 1\n", 0,
		 "QuickCombatAnimations: off: EnableVisualAdditions = 0 (default) switches off every visual addition"},
		// the switch on, its own line at the default or 0
		{"[Extras]\nEnableVisualAdditions = 1\n", 0, "QuickCombatAnimations: off: QuickCombatAnimations = 0 (default)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 0\n", 0,
		 "QuickCombatAnimations: off: QuickCombatAnimations = 0 (from the file)"},
		// the extra on, the options it works under not
		{"[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", 0,
		 "QuickCombatAnimations: off: ServerRenderer = 0 (default): the game draws the map and the units"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 0\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", 0,
		 "QuickCombatAnimations: off: ServerUnits = 0 (from the file): the game draws the units"},
		// ticket 4781: ServerUnits at its default 1 (no line) is enough
		{"[Renderer]\nServerRenderer = 1\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", 1,
		 "QuickCombatAnimations: in effect (QuickCombatAnimations = 1 from the file; EnableVisualAdditions = 1 from the file)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\nServerCombat = 0\n[Extras]\nEnableVisualAdditions = 1\n"
		 "QuickCombatAnimations = 1\n",
		 0, "QuickCombatAnimations: off: ServerCombat = 0 (from the file): the game times the fights"},
		// in effect: ServerCombat at its default 1, or set
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", 1,
		 "QuickCombatAnimations: in effect (QuickCombatAnimations = 1 from the file; EnableVisualAdditions = 1 from the file)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\nServerCombat = 1\n[Extras]\nEnableVisualAdditions = 1\n"
		 "quickcombatanimations = 1\n",
		 1, "QuickCombatAnimations: in effect (QuickCombatAnimations = 1 from the file; EnableVisualAdditions = 1 from the file)"},
		// EnableBugfixes is not its switch
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 1\n"
		 "QuickCombatAnimations = 1\n",
		 1, "QuickCombatAnimations: in effect"},
		// the visual switch off wins over everything else being on
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 0\nQuickCombatAnimations = 1\n", 0,
		 "QuickCombatAnimations: off: EnableVisualAdditions = 0 (from the file) switches off every visual addition"},
	};
	for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c)
	{
		Options t;
		Sink st;
		const unsigned nw = P(cases[c].text, t, st);
		char ln[400];
		const int v = QuickCombatAnimationsState(t, ln, sizeof(ln));
		const ExtraState x = Extra(t, kQuickCombatAnimations);
		const bool ok = nw == 0 && v == cases[c].value && strstr(ln, cases[c].line) == ln &&
		                (v == 0 || (x.on && x.value == 1)) && QuickCombatAnimationsState(t, NULL, 0) == v;
		if (!ok)
			printf("  QuickCombatAnimations case %u: %u warnings, value %d, line '%s' (want %d, '%s'): %s", (unsigned)c, nw, v,
			       ln, cases[c].value, cases[c].line, st.text);
		CHECK(ok);
	}
	{
		// a short buffer: the line is cut, the value is not
		Options t;
		Sink st;
		CHECK(P("[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n",
		        t, st) == 0);
		char small[8];
		CHECK(QuickCombatAnimationsState(t, small, sizeof(small)) == 1 && strcmp(small, "QuickCo") == 0);
		// the start log's line (DescribeExtra) names the extra's own state only; the consumer's line adds the rest
		char dd[300];
		DescribeExtra(t, kQuickCombatAnimations, dd, sizeof(dd));
		CHECK(strstr(dd, "QuickCombatAnimations: in effect") == dd);
		Options u;
		Sink su;
		CHECK(P("[Renderer]\nServerCombat = 0\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", u, su) == 0);
		DescribeExtra(u, kQuickCombatAnimations, dd, sizeof(dd));
		CHECK(strstr(dd, "QuickCombatAnimations: in effect") == dd && QuickCombatAnimationsState(u, NULL, 0) == 0);
	}
	// bad values: one warning each, the default 0, not from the file
	const char* bad[] = {"2", "-1", "yes", "on", "1x", "", "1.0", "99999999999"};
	for (size_t b = 0; b < sizeof(bad) / sizeof(bad[0]); ++b)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = %s\n", bad[b]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.QuickCombatAnimations() == 0 && g.fromFile[kQuickCombatAnimations] == 0 &&
		                g.EnableVisualAdditions() == 1 && sb.Has("QuickCombatAnimations") &&
		                QuickCombatAnimationsState(g, NULL, 0) == 0;
		if (!ok)
			printf("  QuickCombatAnimations bad value '%s': %u warnings, value %d: %s", bad[b], n, g.QuickCombatAnimations(),
			       sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nQuickCombatAnimations = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: QuickCombatAnimations = 2: not a whole number from 0 to 1; the default 0 is used"));
		// a later bad line takes the default, not the earlier good one (the format's rule)
		Options h;
		Sink sh;
		CHECK(P("[Extras]\nQuickCombatAnimations = 1\nQuickCombatAnimations = 3\n", h, sh) == 2 && h.QuickCombatAnimations() == 0);
		// outside its home section: honoured with a warning
		Options k;
		Sink sk;
		CHECK(P("[Renderer]\nQuickCombatAnimations = 1\n", k, sk) == 1 && k.QuickCombatAnimations() == 1 &&
		      k.fromFile[kQuickCombatAnimations] == 1);
	}
	// the default file: in the [Extras] block, among the visual additions after PerimeterGarrisons (32) and before the road
	// options (which close the category), commented at 0; the round trip gives the defaults with no warning
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* ex = strstr(buf, "\r\n[Extras]\r\n");
	const char* va = strstr(buf, "\r\n; EnableVisualAdditions = 0\r\n");
	const char* pg = strstr(buf, "\r\n; PerimeterGarrisons = 0\r\n");
	const char* qc = strstr(buf, "\r\n; QuickCombatAnimations = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < 60000 &&ex && va && pg && qc && road && ex < va && va < pg && pg < qc && qc < road);
	CHECK(strstr(buf, "\r\n;   1 = on (also needs EnableVisualAdditions = 1): every fight shown briefly.\r\n"
	                  "; QuickCombatAnimations = 0\r\n") != NULL);
	Options back;
	Sink s6;
	CHECK(Parse(buf, n, back, Collect, &s6) == 0 && back.QuickCombatAnimations() == 0 &&
	      back.fromFile[kQuickCombatAnimations] == 0 && QuickCombatAnimationsState(back, NULL, 0) == 0);
}

// Ticket 4988 (epic 0455 X7; research/05 extras-units.md 4988): [Extras] AirAnimationMaxSeconds, id 50: a visual addition,
// 0 off (default: every air fight at its stock length) / 1..20 seconds; AirAnimationMaxSecondsState() adds what it works
// under by QuickCombatAnimationsState's rule (ServerRenderer, ServerUnits, ServerCombat) and gives the one log line with its
// own key; bad values refused with one warning; written in the [Extras] block among the visual additions, before the road
// options.
void TestAirAnimationMaxSeconds()
{
	Options o;
	CHECK(kAirAnimationMaxSeconds == 50 && kMaxFrameRate == 49 && kCount == 76);
	CHECK(o.AirAnimationMaxSeconds() == 0 && o.Get(kAirAnimationMaxSeconds) == 0 && o.fromFile[kAirAnimationMaxSeconds] == 0);
	const Def& d = Definition(kAirAnimationMaxSeconds);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "AirAnimationMaxSeconds") == 0 && d.type == kTypeInt &&
	      d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 20 && d.category == kCatVisual && d.needsKey == NULL &&
	      d.title && strlen(d.title) <= 45 && d.testOnly == 0 && d.valueCategory == NULL);
	CHECK(strstr(d.help, "(also needs EnableVisualAdditions = 1)") != NULL && strstr(d.help, "Needs ServerUnits = 1") != NULL &&
	      strstr(d.help, "ServerCombat = 1") != NULL && strstr(d.help, "  0 = off (default)") != NULL &&
	      strstr(d.help, "  1 to 20 = ") != NULL);
	CHECK(FindKey("airanimationmaxseconds", 22) == kAirAnimationMaxSeconds &&
	      FindKey("AIRANIMATIONMAXSECONDS", 22) == kAirAnimationMaxSeconds && FindKey("AirAnimationMaxSecond", 21) == kCount &&
	      FindKey("AirAnimationMaxSecondss", 23) == kCount);
	ExtraState e = Extra(o, kAirAnimationMaxSeconds);
	CHECK(!e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == kEnableVisualAdditions);
	char line[400];
	CHECK(AirAnimationMaxSecondsState(o, line, sizeof(line)) == 0 &&
	      strcmp(line, "AirAnimationMaxSeconds: off: EnableVisualAdditions = 0 (default) switches off every visual addition") == 0);
	CHECK(AirAnimationMaxSecondsState(o, NULL, 0) == 0);
	struct Case
	{
		const char* text;
		int value;
		const char* line;
	};
	const Case cases[] = {
		{"[Extras]\nAirAnimationMaxSeconds = 2\n", 0,
		 "AirAnimationMaxSeconds: off: EnableVisualAdditions = 0 (default) switches off every visual addition"},
		{"[Extras]\nEnableVisualAdditions = 1\n", 0, "AirAnimationMaxSeconds: off: AirAnimationMaxSeconds = 0 (default)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 0\n", 0,
		 "AirAnimationMaxSeconds: off: AirAnimationMaxSeconds = 0 (from the file)"},
		{"[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 2\n", 0,
		 "AirAnimationMaxSeconds: off: ServerRenderer = 0 (default): the game draws the map and the units"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 0\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 2\n", 0,
		 "AirAnimationMaxSeconds: off: ServerUnits = 0 (from the file): the game draws the units"},
		// ticket 4781: ServerUnits at its default 1 (no line) is enough
		{"[Renderer]\nServerRenderer = 1\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 2\n", 2,
		 "AirAnimationMaxSeconds: in effect (AirAnimationMaxSeconds = 2 from the file; EnableVisualAdditions = 1 from the file)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\nServerCombat = 0\n[Extras]\nEnableVisualAdditions = 1\n"
		 "AirAnimationMaxSeconds = 2\n",
		 0, "AirAnimationMaxSeconds: off: ServerCombat = 0 (from the file): the game times the fights"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 2\n", 2,
		 "AirAnimationMaxSeconds: in effect (AirAnimationMaxSeconds = 2 from the file; EnableVisualAdditions = 1 from the file)"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 1\n", 1,
		 "AirAnimationMaxSeconds: in effect"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\nServerCombat = 1\n[Extras]\nEnableVisualAdditions = 1\n"
		 "airanimationmaxseconds = 20\n",
		 20, "AirAnimationMaxSeconds: in effect"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 1\n"
		 "AirAnimationMaxSeconds = 5\n",
		 5, "AirAnimationMaxSeconds: in effect"},
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 0\nAirAnimationMaxSeconds = 2\n", 0,
		 "AirAnimationMaxSeconds: off: EnableVisualAdditions = 0 (from the file) switches off every visual addition"},
		// the two route S extras are independent: QuickCombatAnimations on does not switch the cap on, nor the other way
		{"[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nQuickCombatAnimations = 1\n", 0,
		 "AirAnimationMaxSeconds: off: AirAnimationMaxSeconds = 0 (default)"},
	};
	for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c)
	{
		Options t;
		Sink st;
		const unsigned nw = P(cases[c].text, t, st);
		char ln[400];
		const int v = AirAnimationMaxSecondsState(t, ln, sizeof(ln));
		const ExtraState x = Extra(t, kAirAnimationMaxSeconds);
		const bool ok = nw == 0 && v == cases[c].value && strstr(ln, cases[c].line) == ln &&
		                (v == 0 || (x.on && x.value == v)) && AirAnimationMaxSecondsState(t, NULL, 0) == v;
		if (!ok)
			printf("  AirAnimationMaxSeconds case %u: %u warnings, value %d, line '%s' (want %d, '%s'): %s", (unsigned)c, nw, v,
			       ln, cases[c].value, cases[c].line, st.text);
		CHECK(ok);
	}
	{
		Options t;
		Sink st;
		CHECK(P("[Renderer]\nServerRenderer = 1\nServerUnits = 1\n[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = 2\n"
		        "QuickCombatAnimations = 0\n",
		        t, st) == 0);
		CHECK(AirAnimationMaxSecondsState(t, NULL, 0) == 2 && QuickCombatAnimationsState(t, NULL, 0) == 0);
		char small[8];
		CHECK(AirAnimationMaxSecondsState(t, small, sizeof(small)) == 2 && strcmp(small, "AirAnim") == 0);
	}
	// every value 0..20 is taken from the file; bad values: one warning each, the default 0, not from the file
	int good = 0;
	for (int v = 0; v <= 20; ++v)
	{
		char text[96];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nAirAnimationMaxSeconds = %d\n", v);
		Options g;
		Sink sg;
		if (P(text, g, sg) == 0 && g.AirAnimationMaxSeconds() == v && g.fromFile[kAirAnimationMaxSeconds] == 1) ++good;
		else printf("  AirAnimationMaxSeconds good value %d: value %d: %s", v, g.AirAnimationMaxSeconds(), sg.text);
	}
	CHECK(good == 21);
	const char* bad[] = {"21", "-1", "2s", "two", "2.5", "", "0x2", "on", "99999999999"};
	for (size_t b = 0; b < sizeof(bad) / sizeof(bad[0]); ++b)
	{
		char text[128];
		_snprintf_s(text, sizeof(text), _TRUNCATE, "[Extras]\nEnableVisualAdditions = 1\nAirAnimationMaxSeconds = %s\n", bad[b]);
		Options g;
		Sink sb;
		const unsigned n = P(text, g, sb);
		const bool ok = n == 1 && g.AirAnimationMaxSeconds() == 0 && g.fromFile[kAirAnimationMaxSeconds] == 0 &&
		                g.EnableVisualAdditions() == 1 && sb.Has("AirAnimationMaxSeconds") &&
		                AirAnimationMaxSecondsState(g, NULL, 0) == 0;
		if (!ok)
			printf("  AirAnimationMaxSeconds bad value '%s': %u warnings, value %d: %s", bad[b], n, g.AirAnimationMaxSeconds(),
			       sb.text);
		CHECK(ok);
	}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nAirAnimationMaxSeconds = 21\n", g, sb) == 1 &&
		      sb.Has("line 2: AirAnimationMaxSeconds = 21: not a whole number from 0 to 20; the default 0 is used"));
	}
	// the default file: in the [Extras] block among the visual additions, after AirRebaseFlight (47) and before the road
	// options, commented at 0; the round trip gives the defaults with no warning
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* va = strstr(buf, "\r\n; EnableVisualAdditions = 0\r\n");
	const char* qc = strstr(buf, "\r\n; QuickCombatAnimations = 0\r\n");
	const char* air = strstr(buf, "\r\n; AirAnimationMaxSeconds = 0\r\n");
	const char* road = strstr(buf, "\r\n; RoadLayout = 0\r\n");
	CHECK(n < 60000 &&va && qc && air && road && va < qc && qc < air && air < road);
	CHECK(strstr(buf, "\r\n;   1 to 20 = at most this many seconds (also needs EnableVisualAdditions = 1).\r\n"
	                  "; AirAnimationMaxSeconds = 0\r\n") != NULL);
	Options back;
	Sink s6;
	CHECK(Parse(buf, n, back, Collect, &s6) == 0 && back.AirAnimationMaxSeconds() == 0 &&
	      back.fromFile[kAirAnimationMaxSeconds] == 0 && AirAnimationMaxSecondsState(back, NULL, 0) == 0);
}

// Ticket 0787 (D255; research/07 deferred-ai-deals-spec.md 3.2, 7.7; the MC 2026-11-27, #19070/#19072 on spec O1): the third
// Extras category. [Extras] EnableGameplayChanges (id 43, a switch, default 0) and its first member DeferAIDiplomacy (id 41,
// a gameplay change, default 0): in effect only with the switch AND its own line at 1; bad values refused with one warning;
// written in the [Extras] block (the switch after EnableVisualAdditions, the member after every visual addition and road
// option); the other two switches do not govern it.
void TestDeferAIDiplomacy()
{
	Options o;
	CHECK(kDeferAIDiplomacy == 41 && kEnableGameplayChanges == 43 && kQuickCombatAnimations == 42 && kCount == 76);
	CHECK(o.DeferAIDiplomacy() == 0 && o.EnableGameplayChanges() == 0 && o.fromFile[kDeferAIDiplomacy] == 0 &&
	      o.fromFile[kEnableGameplayChanges] == 0);
	const Def& d = Definition(kDeferAIDiplomacy);
	CHECK(strcmp(d.section, "Extras") == 0 && strcmp(d.key, "DeferAIDiplomacy") == 0 && d.type == kTypeInt &&
	      d.defaultValue == 0 && d.minValue == 0 && d.maxValue == 1 && d.category == kCatGameplay && d.needsKey == NULL &&
	      d.title && strcmp(d.title, "AI diplomacy waits for your turn") == 0 && d.testOnly == 0 && d.valueCategory == NULL);
	// the help names the switch (the installer's page puts the box under it), single player and hot seat, the saves
	CHECK(strstr(d.help, "(also needs EnableGameplayChanges = 1)") != NULL && strstr(d.help, "Single player and hot seat") != NULL &&
	      strstr(d.help, "network games do not change") != NULL && strstr(d.help, "Not kept in saves") != NULL &&
	      strstr(d.help, "  0 = off (default)") != NULL && strstr(d.help, "  1 = on") != NULL &&
	      strstr(d.help, "EnableVisualAdditions") == NULL && strstr(d.help, "EnableBugfixes") == NULL);
	// every help line is ASCII and under 100 characters (the default file's rule)
	{
		size_t len = 0;
		bool ascii = true;
		size_t longest = 0;
		for (const char* c = d.help; *c; ++c)
		{
			ascii = ascii && (unsigned char)*c < 0x80;
			if (*c == '\n') len = 0;
			else if (++len > longest) longest = len;
		}
		CHECK(ascii && longest < 100);
	}
	CHECK(FindKey("deferaidiplomacy", 16) == kDeferAIDiplomacy && FindKey("DEFERAIDIPLOMACY", 16) == kDeferAIDiplomacy &&
	      FindKey("DeferAIDiplomac", 15) == kCount && FindKey("DeferAIDiplomacyy", 17) == kCount);
	ExtraState e = Extra(o, kDeferAIDiplomacy);
	CHECK(!e.on && e.value == 0 && e.why == kExtraCategoryOff && e.decidedBy == kEnableGameplayChanges);
	struct Case
	{
		const char* text;
		bool on;
		const char* line;
	};
	const Case cases[] = {
		{"", false, "DeferAIDiplomacy: off: EnableGameplayChanges = 0 (default) switches off every gameplay change"},
		{"[Extras]\nDeferAIDiplomacy = 1\n", false,
		 "DeferAIDiplomacy: off: EnableGameplayChanges = 0 (default) switches off every gameplay change"},
		{"[Extras]\nEnableGameplayChanges = 0\nDeferAIDiplomacy = 1\n", false,
		 "DeferAIDiplomacy: off: EnableGameplayChanges = 0 (from the file) switches off every gameplay change"},
		{"[Extras]\nEnableGameplayChanges = 1\n", false, "DeferAIDiplomacy: off: DeferAIDiplomacy = 0 (default)"},
		{"[Extras]\nEnableGameplayChanges = 1\nDeferAIDiplomacy = 0\n", false,
		 "DeferAIDiplomacy: off: DeferAIDiplomacy = 0 (from the file)"},
		{"[Extras]\nEnableGameplayChanges = 1\nDeferAIDiplomacy = 1\n", true,
		 "DeferAIDiplomacy: in effect (DeferAIDiplomacy = 1 from the file; EnableGameplayChanges = 1 from the file)"},
		{"[extras]\nenablegameplaychanges = 1\ndeferaidiplomacy = 1\n", true, "DeferAIDiplomacy: in effect"},
		// the other two switches do not govern it, either way
		{"[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 0\nEnableGameplayChanges = 1\nDeferAIDiplomacy = 1\n", true,
		 "DeferAIDiplomacy: in effect"},
		{"[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 1\nDeferAIDiplomacy = 1\n", false,
		 "DeferAIDiplomacy: off: EnableGameplayChanges = 0 (default)"},
	};
	for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c)
	{
		Options t;
		Sink st;
		const unsigned nw = P(cases[c].text, t, st);
		const ExtraState x = Extra(t, kDeferAIDiplomacy);
		char ln[400];
		DescribeExtra(t, kDeferAIDiplomacy, ln, sizeof(ln));
		const bool ok = nw == 0 && x.on == cases[c].on && x.value == (cases[c].on ? 1 : 0) && strstr(ln, cases[c].line) == ln &&
		                (x.on ? x.decidedBy == kDeferAIDiplomacy && x.why == kExtraOn : true) && t.Extra(kDeferAIDiplomacy).on == x.on;
		if (!ok)
			printf("  DeferAIDiplomacy case %u: %u warnings, on %d, line '%s' (want %d, '%s'): %s", (unsigned)c, nw, (int)x.on, ln,
			       (int)cases[c].on, cases[c].line, st.text);
		CHECK(ok);
	}
	// the switch also governs any later gameplay row (ExtraOf over a row not in the table)
	{
		const Def g = {"Extras", "OtherChange", kTypeInt, 0, 0, 1, "", kCatGameplay, NULL, "Other change"};
		Options t;
		Sink st;
		CHECK(P("[Extras]\nEnableGameplayChanges = 1\n", t, st) == 0);
		CHECK(ExtraOf(g, 1, NULL, t).on && ExtraOf(g, 0, NULL, t).why == kExtraFlagOff);
		Options u;
		CHECK(!ExtraOf(g, 1, NULL, u).on && ExtraOf(g, 1, NULL, u).why == kExtraCategoryOff &&
		      ExtraOf(g, 1, NULL, u).decidedBy == kEnableGameplayChanges);
		char ln[300];
		DescribeExtraOf(g, 1, true, ExtraOf(g, 1, NULL, u), u, ln, sizeof(ln));
		CHECK(strcmp(ln, "OtherChange: off: EnableGameplayChanges = 0 (default) switches off every gameplay change") == 0);
	}
	// bad values: one warning each, the default 0, not from the file
	const char* bad[] = {"2", "-1", "yes", "on", "1x", "", "1.0", "99999999999"};
	for (size_t b = 0; b < sizeof(bad) / sizeof(bad[0]); ++b)
		for (int which = 0; which < 2; ++which)
		{
			char text[160];
			_snprintf_s(text, sizeof(text), _TRUNCATE, which ? "[Extras]\nEnableGameplayChanges = %s\nDeferAIDiplomacy = 1\n"
			                                                 : "[Extras]\nEnableGameplayChanges = 1\nDeferAIDiplomacy = %s\n",
			            bad[b]);
			Options g;
			Sink sb;
			const unsigned n = P(text, g, sb);
			const Id id = which ? kEnableGameplayChanges : kDeferAIDiplomacy;
			const bool ok = n == 1 && g.Get(id) == 0 && g.fromFile[id] == 0 && sb.Has(Definition(id).key) &&
			                !Extra(g, kDeferAIDiplomacy).on;
			if (!ok) printf("  DeferAIDiplomacy bad value '%s' (%s): %u warnings: %s", bad[b], Definition(id).key, n, sb.text);
			CHECK(ok);
		}
	{
		Options g;
		Sink sb;
		CHECK(P("[Extras]\nDeferAIDiplomacy = 2\n", g, sb) == 1 &&
		      sb.Has("line 2: DeferAIDiplomacy = 2: not a whole number from 0 to 1; the default 0 is used"));
		Options k;
		Sink sk;   // outside its home section: honoured with a warning
		CHECK(P("[Performance]\nDeferAIDiplomacy = 1\n", k, sk) == 1 && k.DeferAIDiplomacy() == 1 && k.fromFile[kDeferAIDiplomacy] == 1);
	}
	// the default file: the switch after EnableVisualAdditions and before the first bugfix; the member last in the
	// [Extras] block, after the road options; both commented at 0; the round trip gives the defaults with no warning
	static char buf[65536];
	const size_t n = DefaultFileText(buf, sizeof(buf));
	const char* ex = strstr(buf, "\r\n[Extras]\r\n");
	const char* va = strstr(buf, "\r\n; EnableVisualAdditions = 0\r\n");
	const char* gc = strstr(buf, "\r\n; EnableGameplayChanges = 0\r\n");
	const char* fix = strstr(buf, "\r\n; FixUnknownWonderBase = 1\r\n");
	const char* rw = strstr(buf, "\r\n; RoadJitter = 0\r\n");
	const char* da = strstr(buf, "\r\n; DeferAIDiplomacy = 0\r\n");
	CHECK(n < 60000 &&ex && va && gc && fix && rw && da && ex < va && va < gc && gc < fix && rw < da);
	CHECK(da && strcmp(da, "\r\n; DeferAIDiplomacy = 0\r\n") == 0);   // the last line of the file
	CHECK(strstr(buf, "\r\n;   1 = on (also needs EnableGameplayChanges = 1): the AI's contacts wait for your turn.\r\n"
	                  "; DeferAIDiplomacy = 0\r\n") != NULL);
	Options back;
	Sink s6;
	CHECK(Parse(buf, n, back, Collect, &s6) == 0 && back.DeferAIDiplomacy() == 0 && back.EnableGameplayChanges() == 0 &&
	      back.fromFile[kDeferAIDiplomacy] == 0 && back.fromFile[kEnableGameplayChanges] == 0 &&
	      !Extra(back, kDeferAIDiplomacy).on);
}

// Ticket 5667 (D426 step 2): every option carries its live-change group (A-E, design 4.3) and its multiplayer field
// (design 4.4), both set from where the code takes the value (research/06-tooling-and-workflows/live-options.md
// section 2). A row with a key that lacks either fails here; a reserved row has neither.
bool LiveSorted(unsigned char live, unsigned char mp)
{
	return live >= kLiveAtOnce && live <= kLiveNextStart && mp >= kMpMustMatch && mp <= kMpUnknown;
}
void TestLiveAndMultiplayer()
{
	// the check itself: a row without the two fields (a new option added without sorting) is not sorted
	const Def unsorted = {"Extras", "FixSynthetic", kTypeInt, 0, 0, 1, "", kCatBugfix, NULL, "Synthetic"};
	CHECK(!LiveSorted(unsorted.live, unsorted.multiplayer));
	CHECK(!LiveSorted(kLiveAtOnce, kMpUnset) && !LiveSorted(kLiveUnset, kMpPictureOnly) && !LiveSorted(6, kMpUnknown) &&
	      !LiveSorted(kLiveRedraw, 4));
	CHECK(LiveSorted(kLiveNextStart, kMpUnknown) && LiveSorted(kLiveAtOnce, kMpMustMatch));
	int sorted = 0, perGroup[kLiveNextStart + 1] = {0}, perMp[kMpUnknown + 1] = {0};
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0])
		{
			if (d.live || d.multiplayer) printf("  live: reserved row %d carries a group or a multiplayer field\n", i);
			CHECK(d.live == kLiveUnset && d.multiplayer == kMpUnset);
			continue;
		}
		const bool ok = LiveSorted(d.live, d.multiplayer);
		if (!ok)
			printf("  live: %s lacks its live-change group (%d) or multiplayer field (%d): sort it (live-options.md 2)\n",
			       d.key, d.live, d.multiplayer);
		CHECK(ok);
		if (!ok) continue;
		++sorted;
		++perGroup[d.live];
		++perMp[d.multiplayer];
		// design 4.4: every gameplay change changes the simulation
		if (d.category == kCatGameplay) CHECK(d.multiplayer == kMpMustMatch);
	}
	for (int i = 0; i < kTextCount; ++i)
	{
		const TextDef& d = TextDefinition((TextId)i);
		const bool ok = LiveSorted(d.live, d.multiplayer);
		if (!ok) printf("  live: %s lacks its live-change group or multiplayer field\n", d.key);
		CHECK(ok);
		if (!ok) continue;
		++sorted;
		++perGroup[d.live];
		++perMp[d.multiplayer];
	}
	// the sorting of 2026-12-17 (live-options.md 2.1): 60 options, A 28, B 16, C 8, D 3, E 5; 7 must match, 43 picture
	// only, 10 unknown. A change of an option's group changes these counts, and live-options.md 2 with it. Ticket 5732:
	// ServerFarmFields C -> D (C 8 -> 7, D 5 -> 6); then SaveStreamReadAhead and LeaderScenes D -> E (D 6 -> 4, E 6 -> 8): the
	// proxy takes both once, at its boot. Ticket 5549: LeaderWarThemeAtWar, E and picture only (62 options until it).
	// Ticket 5872: FixWallBuffers, D and picture only (63 options until it). Ticket 5874: FixMusicKeptSound, E and picture
	// only (64 options until it). Ticket 5701: TerrainFactor2Grid, A and picture only (65 options until it). Ticket 5605:
	// LeanLuaCrossing, E and must match (66 options until it; E 8 -> 9)
	// Ticket 5645: EndTurnQuickTick in A; SaveWriteBlocks, BackgroundAutosave, AutosaveBufferReuse and BakeFreshFirst in E;
	// all picture only (67 options until it)
	// Ticket 6046: SyncCheck, E and must match (72 options until it; E 12 -> 13, must match 8 -> 9)
	// Ticket 5924: LeaderWarThemeAtWar and FixMusicKeptSound E -> A (A 28 -> 30, E 10 -> 8)
	// Ticket 5980: AircraftDamageSmoke D -> A (A 30 -> 31, D 7 -> 6)
	// Ticket 5739: SaveStreamReadAhead E -> D again (D 6 -> 7, E 9 -> 8): the proxy asks for the value in force at each load
	if (sorted != 73 || perGroup[kLiveAtOnce] != 32 || perGroup[kLiveRedraw] != 14 || perGroup[kLiveHandOver] != 7 ||
	    perGroup[kLiveNextLoad] != 7 || perGroup[kLiveNextStart] != 13 || perMp[kMpMustMatch] != 9 ||
	    perMp[kMpPictureOnly] != 54 || perMp[kMpUnknown] != 10)
		printf("  live: %d sorted; A %d B %d C %d D %d E %d; must match %d, picture only %d, unknown %d\n", sorted,
		       perGroup[kLiveAtOnce], perGroup[kLiveRedraw], perGroup[kLiveHandOver], perGroup[kLiveNextLoad],
		       perGroup[kLiveNextStart], perMp[kMpMustMatch], perMp[kMpPictureOnly], perMp[kMpUnknown]);
	CHECK(sorted == 73);
	CHECK(perGroup[kLiveAtOnce] == 32 && perGroup[kLiveRedraw] == 14 && perGroup[kLiveHandOver] == 7 &&
	      perGroup[kLiveNextLoad] == 7 && perGroup[kLiveNextStart] == 13);
	CHECK(Definition(kSaveStreamReadAhead).live == kLiveNextLoad && Definition(kLeaderScenes).live == kLiveNextStart);
	CHECK(Definition(kFreeTerrainReserve).live == kLiveNextLoad && Definition(kFixUnknownWonderBase).live == kLiveNextLoad &&
	      Definition(kAircraftDamageSmoke).live == kLiveAtOnce && Definition(kPackTerrain).live == kLiveNextLoad &&
	      Definition(kLeaderScenesKept).live == kLiveNextLoad && Definition(kFixWallBuffers).live == kLiveNextLoad);
	CHECK(perMp[kMpMustMatch] == 9 && perMp[kMpPictureOnly] == 54 && perMp[kMpUnknown] == 10);
	// design 4.4 (D426): until ticket 5434 is done these are "must match"
	const Id mustMatch[] = {kHiddenEmbarks, kAiSkipVisualDrain, kAiDrainUnordered, kGameEventsOneCrossing,
	                        kPlotYieldsOneCrossing, kEnableGameplayChanges, kDeferAIDiplomacy, kSyncCheck};
	for (size_t i = 0; i < sizeof(mustMatch) / sizeof(mustMatch[0]); ++i)
		CHECK(Definition(mustMatch[i]).multiplayer == kMpMustMatch);
	// design 4.3: the patch's main switch cannot act in a running game (shown, not changeable). Epic 5671: each of the
	// eight options that move a drawing pass is in exactly one of two groups: handed over in the running game (C), or
	// taken at the next load (D; ticket 5732)
	CHECK(Definition(kServerRenderer).live == kLiveNextStart);
	const Id handOver[] = {kServerUnits, kServerCombat, kServerCities, kServerLandmarks, kServerArc, kServerPath,
	                       kServerMinimap};
	const Id nextLoad[] = {kServerFarmFields};
	for (size_t i = 0; i < sizeof(handOver) / sizeof(handOver[0]); ++i) CHECK(Definition(handOver[i]).live == kLiveHandOver);
	for (size_t i = 0; i < sizeof(nextLoad) / sizeof(nextLoad[0]); ++i) CHECK(Definition(nextLoad[i]).live == kLiveNextLoad);
	CHECK(sizeof(handOver) / sizeof(handOver[0]) + sizeof(nextLoad) / sizeof(nextLoad[0]) == 8);
	// the names docs/OPTIONS.md shows
	CHECK(strcmp(LiveGroupLetter(kLiveAtOnce), "A") == 0 && strcmp(LiveGroupLetter(kLiveRedraw), "B") == 0 &&
	      strcmp(LiveGroupLetter(kLiveHandOver), "C") == 0 && strcmp(LiveGroupLetter(kLiveNextLoad), "D") == 0 &&
	      strcmp(LiveGroupLetter(kLiveNextStart), "E") == 0);
	CHECK(strcmp(LiveGroupLetter(kLiveUnset), "?") == 0 && strcmp(LiveGroupLetter(6), "?") == 0 &&
	      strcmp(LiveGroupLetter(255), "?") == 0);
	CHECK(strcmp(MultiplayerName(kMpMustMatch), "must match") == 0 &&
	      strcmp(MultiplayerName(kMpPictureOnly), "picture only") == 0 && strcmp(MultiplayerName(kMpUnknown), "unknown") == 0);
	CHECK(strcmp(MultiplayerName(kMpUnset), "?") == 0 && strcmp(MultiplayerName(4), "?") == 0 &&
	      strcmp(MultiplayerName(255), "?") == 0);
}

void TestDocs(const char* docsPath)
{
	FILE* f = NULL;
	CHECK(fopen_s(&f, docsPath, "rb") == 0 && f);
	if (!f) return;
	static char doc[131072];   // 65536 until ticket 0797 (the document passed 62 KB)
	const size_t n = fread(doc, 1, sizeof(doc) - 1, f);
	fclose(f);
	doc[n] = 0;
	CHECK(n > 0);
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0]) continue;   // a reserved id (ticket 4875): no key, nothing documented
		char want[200];
		_snprintf_s(want, sizeof(want), _TRUNCATE, "%s = %d", d.key, d.defaultValue);
		const bool hasLine = strstr(doc, want) != NULL;
		_snprintf_s(want, sizeof(want), _TRUNCATE, "[%s]", d.section);
		const bool hasSection = strstr(doc, want) != NULL;
		if (!hasLine || !hasSection) printf("  docs: %s or [%s] missing in %s\n", d.key, d.section, docsPath);
		CHECK(hasLine && hasSection);
	}
	for (int i = 0; i < kTextCount; ++i)  // ticket 0680: the text options, with the default in quotes
	{
		const TextDef& d = TextDefinition((TextId)i);
		char want[200];
		_snprintf_s(want, sizeof(want), _TRUNCATE, "%s = \"%s\"", d.key, d.defaultValue);
		const bool hasLine = strstr(doc, want) != NULL;
		_snprintf_s(want, sizeof(want), _TRUNCATE, "[%s]", d.section);
		const bool hasSection = strstr(doc, want) != NULL;
		if (!hasLine || !hasSection) printf("  docs: %s or [%s] missing in %s\n", d.key, d.section, docsPath);
		CHECK(hasLine && hasSection);
	}
	CHECK(strstr(doc, "VP64Options.ini") != NULL);
	// ticket 5667: the table "When a change takes effect" names every option with its live-change group and its
	// multiplayer field, as the option table has them
	CHECK(strstr(doc, "\n## When a change takes effect") != NULL);
	for (int i = 0; i < kCount + kTextCount; ++i)
	{
		const char *section = NULL, *key = NULL;
		unsigned char live = 0, mp = 0;
		if (i < kCount)
		{
			const Def& d = Definition((Id)i);
			if (!d.key[0]) continue;
			section = d.section, key = d.key, live = d.live, mp = d.multiplayer;
		}
		else
		{
			const TextDef& d = TextDefinition((TextId)(i - kCount));
			section = d.section, key = d.key, live = d.live, mp = d.multiplayer;
		}
		char want[200];
		_snprintf_s(want, sizeof(want), _TRUNCATE, "| `[%s] %s` | %s | %s |", section, key, LiveGroupLetter(live),
		            MultiplayerName(mp));
		const bool has = strstr(doc, want) != NULL;
		if (!has) printf("  docs: the row '%s' is missing in %s\n", want, docsPath);
		CHECK(has);
	}
	// ticket 0896 (D316): HideTreadEffect is no option; the document says so and gives no default line for it
	CHECK(strstr(doc, "### [Renderer] HideTreadEffect (no longer an option)") != NULL &&
	      strstr(doc, "HideTreadEffect = 1") == NULL && strstr(doc, "HideTreadEffect = 0") == NULL);
	// ticket 4931: the Extras section of the document, and an entry for each switch
	CHECK(strstr(doc, "\n## Extras") != NULL && strstr(doc, "### [Extras] EnableBugfixes") != NULL &&
	      strstr(doc, "### [Extras] EnableVisualAdditions") != NULL && strstr(doc, "EnableGameplayChanges") != NULL &&
	      strstr(doc, "### [Extras] EnableGameplayChanges") != NULL && strstr(doc, "### [Extras] DeferAIDiplomacy") != NULL);
	// ticket 0787 (acceptance 2): the document carries every effect the installer's help names, in the same words
	{
		const char* effects[] = {"you see the AI's contacts only at the start of your turn",
		                         "an AI that offers peace keeps attacking for the rest of its turn",
		                         "an offer may be rebalanced or withdrawn by your turn",
		                         "pacts and deals you accept start in your turn, not in the AI's",
		                         "the AI reacts to your answers a turn later"};
		const char* help = Definition(kDeferAIDiplomacy).help;
		for (size_t i = 0; i < sizeof(effects) / sizeof(effects[0]); ++i)
		{
			const bool inDoc = strstr(doc, effects[i]) != NULL, inHelp = strstr(help, effects[i]) != NULL;
			if (!inDoc || !inHelp) printf("  docs/help: '%s' missing (document %d, help %d)\n", effects[i], inDoc, inHelp);
			CHECK(inDoc && inHelp);
		}
	}
	CHECK(n < sizeof(doc) - 1);   // the whole document was read (about 64 KB since ticket 0797; 22 KB at 4931)
}
// One-off 9081 (the owner, 2026-11-21): every row with a key has a short title for the installer's options page: 1 to 45
// characters, no trailing period, no tab or line break; a reserved row (an empty key) has none.
void TestTitles()
{
	int n = 0;
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0])
		{
			if (d.title) printf("  titles: reserved row %d has a title\n", i);
			CHECK(d.title == NULL);
			continue;
		}
		const size_t len = d.title ? strlen(d.title) : 0;
		const bool ok = d.title && len >= 1 && len <= 45 && d.title[len - 1] != '.' && !strchr(d.title, '\t') &&
		                !strchr(d.title, '\n') && !strchr(d.title, '\r');
		if (!ok) printf("  titles: %s: '%s' is no title of 1-45 characters without a period, tab or line break\n", d.key,
		                d.title ? d.title : "(none)");
		CHECK(ok);
		++n;
	}
	CHECK(n > 0);
	for (int i = 0; i < kTextCount; ++i)  // ticket 0680: the text options' titles follow the same rule
	{
		const TextDef& d = TextDefinition((TextId)i);
		const size_t len = d.title ? strlen(d.title) : 0;
		CHECK(d.title && len >= 1 && len <= 45 && d.title[len - 1] != '.' && !strchr(d.title, '\t') && !strchr(d.title, '\n'));
	}
}

// Ticket 6111: the options menu's presets (vp64_presets.h). The rules in that file's header.
void TestPresets()
{
	CHECK(kPresetCount == 3 && strcmp(kPresets[0].name, "Vern's Recommended") == 0 &&
	      strcmp(kPresets[1].name, "Fixes Only") == 0 && strcmp(kPresets[2].name, "Low Spec Mode") == 0);
	for (int p = 0; p < kPresetCount; ++p) CHECK(kPresets[p].id[0] && kPresets[p].text[0]);
	int rowOf[kCount];
	for (int i = 0; i < kCount; ++i) rowOf[i] = -1;
	int resource = 0;
	for (int r = 0; r < kPresetRowCount; ++r)
	{
		const PresetRow& row = kPresetRows[r];
		const Id id = FindKey(row.key, strlen(row.key));
		if (id == kCount) printf("  presets: '%s' is no option\n", row.key);
		CHECK(id != kCount);
		if (id == kCount) continue;
		const Def& d = Definition(id);
		CHECK(strcmp(d.key, row.key) == 0 && rowOf[id] == -1 && !d.testOnly);   // the table's own spelling, once, offered
		rowOf[id] = r;
		for (int p = 0; p < kPresetCount; ++p)
		{
			const bool ok = row.value[p] == kKeep || (row.value[p] >= d.minValue && row.value[p] <= d.maxValue);
			if (!ok) printf("  presets: %s: %d is outside %d to %d\n", d.key, row.value[p], d.minValue, d.maxValue);
			CHECK(ok);
		}
		// Low Spec Mode is Fixes Only but for the rows that lower the load, and each of those does change something
		const bool differs = row.value[1] != row.value[2];
		if (differs != (row.resource == 1)) printf("  presets: %s: Low Spec Mode %s Fixes Only, the row's mark is %d\n", d.key,
		                                           differs ? "differs from" : "is as", row.resource);
		CHECK(differs == (row.resource == 1));
		if (row.resource) ++resource;
		// "looks and plays like the base game": an extra of these two kinds is off by its switch, the player's picks stay
		if (d.category == kCatVisual || d.category == kCatGameplay) CHECK(row.value[1] == kKeep && row.value[2] == kKeep);
	}
	CHECK(resource > 0);
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0] || d.testOnly) continue;
		if (rowOf[i] == -1) printf("  presets: %s has no row in options/include/vp64_presets.h: decide its value in each preset\n", d.key);
		CHECK(rowOf[i] != -1);
	}
	// what belongs to the machine, to the logs or to the installer is no preset's business
	const Id never[] = {kServerRenderer, kModelCaptureStaging, kProtonDescriptorHeapOff, kGuardsWhenOff, kKeepRuns, kSyncCheck};
	for (size_t i = 0; i < sizeof(never) / sizeof(never[0]); ++i)
		for (int p = 0; p < kPresetCount && rowOf[never[i]] != -1; ++p) CHECK(kPresetRows[rowOf[never[i]]].value[p] == kKeep);
	// the switches: the visual additions only in the first one, the bug fixes in all
	const PresetRow& visual = kPresetRows[rowOf[kEnableVisualAdditions]];
	const PresetRow& fixes = kPresetRows[rowOf[kEnableBugfixes]];
	CHECK(visual.value[0] == 1 && visual.value[1] == 0 && visual.value[2] == 0);
	CHECK(fixes.value[0] == 1 && fixes.value[1] == 1 && fixes.value[2] == 1);
	CHECK(kPresetRows[rowOf[kMaxFrameRate]].value[2] == 60);   // the owner, 2026-12-27
}
}  // namespace

int main(int argc, char** argv)
{
	if (argc != 3)
	{
		printf("usage: test_options <docs/OPTIONS.md> <scratch folder>\n");
		return 2;
	}
	if (MultiByteToWideChar(CP_ACP, 0, argv[2], -1, g_scratch, MAX_PATH) <= 0) return 2;
	CreateDirectoryW(g_scratch, NULL);
	printf("vp64 options tests (%d-bit)\n", (int)(sizeof(void*) * 8));
	TestDefaults();
	TestValid();
	TestBadValues();
	TestStructure();
	TestDefaultText();
	TestFiles();
	TestConversions();
	TestDefaultPath();
	TestServerRenderer();
	TestWhiteFogMask();
	TestUiDrawListGrowth();
	TestServerUnits();
	TestServerArc();
	TestServerPath();
	TestServerFarmFields();
	TestServerMinimap();   // ticket 5203
	TestTerrainFactor2Grid();   // ticket 5701
	TestAiUpdateTickMs();
	TestAiSkipVisualDrain();
	TestAiDrainUnordered();
	TestModelOptions();
	TestGameEventsOneCrossing();
	TestHiddenEmbarks();
	TestServerCombat();
	TestGuardsWhenOff();
	TestD255Options();      // ticket 0745
	TestKeepRuns();         // ticket 0747
	TestHideTreadEffect();  // ticket 0784; reserved since ticket 0896 (D316)
	TestModelStore();       // ticket 0789
	TestModelCaptureStaging();   // ticket 0925
	TestMaxFrameRate();   // ticket 0959
	TestSaveStreamReadAhead();   // ticket 5252
	TestFreeTerrainReserve();    // ticket 5297
	TestPackTerrain();           // ticket 5780
	TestLeaderScenesKept();      // ticket 5822
	TestExtrasTable();
	TestExtrasSwitches();
	TestExtraOf();
	TestExtra();
	TestFixUnknownWonderBase();   // ticket 0613
	TestFixMinimapUnexplored();   // ticket 0727
	TestFixSmoothWheel();         // ticket 0755
	TestQuickCombatAnimations();  // ticket 0797
	TestDeferAIDiplomacy();       // ticket 0787
	TestFixPillageAtOnce();      // ticket 0891
	TestFixHitlessCityStrike();  // ticket 5159
	TestFixFieldsOverRoads();    // ticket 5175
	TestFixWallBuffers();        // ticket 5872
	TestFixMusicKeptSound();     // ticket 5874
	TestExperimentBriefMovement();   // ticket 5213
	TestProtonDescriptorHeapOff();   // ticket 5260
	TestPlotYieldsOneCrossing();   // ticket 5242
	TestLeanLuaCrossing();         // ticket 5605
	TestMtAiKeys();                // ticket 5645
	TestSyncCheck();               // ticket 6046
	TestAirRebaseFlight();       // ticket 4987
	TestAircraftDamageSmoke();   // ticket 4989
	TestWonderPlacement();       // ticket 5512
	TestWarSongsOnly();          // ticket 5548
	TestLeaderWarThemeAtWar();   // ticket 5549
	TestAirAnimationMaxSeconds();   // ticket 4988
	TestDescribeExtra();
	TestDefaultTextExtras();
	TestTitles();
	TestTextOptions();
	TestLiveAndMultiplayer();   // ticket 5667
	TestPresets();              // ticket 6111
	TestDocs(argv[1]);
	printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
