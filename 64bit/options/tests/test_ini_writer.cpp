// test_ini_writer.cpp - unit tests of options/src/vp64_ini_writer.cpp (ticket 5668, D426 step 3). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Arguments: a scratch folder (files are written there). Built in both trees by options/CMakeLists.txt and under ASan by
// options/test_asan.py. What it checks (the ticket's acceptance): the writer's round trip on the shipped file (every
// option, both ways) and on a hand-edited one, the line it picks, one line changed and nothing else, a broken file, an
// unusable value and an unwritable file reported with the file unchanged; the live read (a value that cannot be used keeps
// the value in force); the message's round trip and its refusals.
#include "vp64_ini_writer.h"
#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#pragma comment(lib, "advapi32.lib")

using namespace Vp64Opt;

namespace Vp64Opt
{
extern DWORD (*g_swapNow)();   // vp64_ini_writer.cpp, ticket 5935: the clock of the swap's wait
extern void (*g_swapWait)(DWORD ms);
}

namespace
{
int g_fail = 0, g_pass = 0;
bool g_deliberate = false;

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

wchar_t g_scratch[MAX_PATH];

void PathIn(wchar_t* out, const wchar_t* name) { _snwprintf_s(out, MAX_PATH, _TRUNCATE, L"%s\\%s", g_scratch, name); }

bool WriteBytes(const wchar_t* path, const void* data, size_t n)
{
	SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	DWORD put = 0;
	const BOOL ok = WriteFile(h, data, (DWORD)n, &put, NULL);
	CloseHandle(h);
	return ok && put == (DWORD)n;
}

size_t ReadBytes(const wchar_t* path, char* buf, size_t cap)
{
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return (size_t)-1;
	DWORD got = 0;
	ReadFile(h, buf, (DWORD)cap, &got, NULL);
	CloseHandle(h);
	return got;
}

int CountTmp()
{
	wchar_t pat[MAX_PATH];
	PathIn(pat, L"*.tmp");
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(pat, &fd);
	if (h == INVALID_HANDLE_VALUE) return 0;
	int n = 0;
	do
		++n;
	while (FindNextFileW(h, &fd));
	FindClose(h);
	return n;
}

// Splits a text into lines (LF, CR or CRLF ends, as Parse): starts and lengths into the arrays; returns the count.
int Lines(const char* t, size_t n, size_t* starts, size_t* lens, int cap)
{
	int k = 0;
	size_t i = 0;
	while (i < n && k < cap)
	{
		const size_t s = i;
		while (i < n && t[i] != '\n' && t[i] != '\r') ++i;
		starts[k] = s;
		lens[k] = i - s;
		++k;
		if (i < n) i += (t[i] == '\r' && i + 1 < n && t[i + 1] == '\n') ? 2 : 1;
	}
	return k;
}

// How a and b differ line by line: *changed = lines that differ at the same place (same count), or *added = 1 when b is
// a with one line put in (no other change). Returns false when it is neither.
bool LineDiff(const char* a, size_t an, const char* b, size_t bn, int* changed, int* added, int* where)
{
	static size_t as[4096], al[4096], bs[4096], bl[4096];
	const int na = Lines(a, an, as, al, 4096), nb = Lines(b, bn, bs, bl, 4096);
	*changed = *added = 0;
	*where = -1;
	if (na == nb)
	{
		for (int i = 0; i < na; ++i)
			if (al[i] != bl[i] || memcmp(a + as[i], b + bs[i], al[i]) != 0)
			{
				++*changed;
				*where = i;
			}
		return true;
	}
	if (nb != na + 1) return false;
	int i = 0;
	while (i < na && al[i] == bl[i] && memcmp(a + as[i], b + bs[i], al[i]) == 0) ++i;
	for (int j = i; j < na; ++j)
		if (al[j] != bl[j + 1] || memcmp(a + as[j], b + bs[j + 1], al[j]) != 0) return false;
	*added = 1;
	*where = i;
	return true;
}

bool LineIs(const char* t, size_t n, int index, const char* want)
{
	static size_t s[4096], l[4096];
	const int k = Lines(t, n, s, l, 4096);
	return index >= 0 && index < k && l[index] == strlen(want) && memcmp(t + s[index], want, l[index]) == 0;
}

char* DefaultText(size_t* n)
{
	*n = DefaultFileText(NULL, 0);
	char* t = (char*)HeapAlloc(GetProcessHeap(), 0, *n + 1);
	DefaultFileText(t, *n + 1);
	return t;
}

// A value of the option other than v (its minimum, else its maximum).
int Other(const Def& d, int v) { return d.minValue != v ? d.minValue : d.maxValue; }

void Num(char* b, size_t cap, int v) { _snprintf_s(b, cap, _TRUNCATE, "%d", v); }

// ---------------------------------------------------------------------------------------------- the shipped file
void TestShippedRoundTrip()
{
	size_t n = 0;
	char* base = DefaultText(&n);
	int done = 0, replaced = 0, inserted = 0;
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0]) continue;
		char v[16];
		const int other = Other(d, d.defaultValue);
		Num(v, sizeof(v), other);
		char* out = NULL;
		size_t on = 0;
		char why[300];
		const EditStatus st = EditText(base, n, d.key, v, &out, &on, why, sizeof(why));
		if (st != kEditDone)
		{
			printf("  (%s: %d %s)\n", d.key, (int)st, why);
			CHECK(st == kEditDone);
			continue;
		}
		int changed = 0, added = 0, where = -1;
		const bool shaped = LineDiff(base, n, out, on, &changed, &added, &where);
		char want[160];
		_snprintf_s(want, sizeof(want), _TRUNCATE, "%s = %d", d.key, other);
		if (d.testOnly)
		{
			// a test value is not in the default file: a line of its own at the end of its home section
			CHECK(shaped && added == 1 && changed == 0 && LineIs(out, on, where, want));
			++inserted;
		}
		else
		{
			CHECK(shaped && changed == 1 && added == 0 && LineIs(out, on, where, want));
			++replaced;
		}
		Options o;
		CHECK(Parse(out, on, o, NULL, NULL) == 0 && o.value[i] == other && o.fromFile[i] == 1);
		// and back to the default: the same line, now "Key = default"
		char dv[16];
		Num(dv, sizeof(dv), d.defaultValue);
		char* back = NULL;
		size_t bn = 0;
		CHECK(EditText(out, on, d.key, dv, &back, &bn, why, sizeof(why)) == kEditDone);
		int c2 = 0, a2 = 0, w2 = -1;
		_snprintf_s(want, sizeof(want), _TRUNCATE, "%s = %d", d.key, d.defaultValue);
		CHECK(back && LineDiff(out, on, back, bn, &c2, &a2, &w2) && c2 == 1 && a2 == 0 && w2 == where &&
		      LineIs(back, bn, w2, want));
		Options o2, o0;
		Parse(back, bn, o2, NULL, NULL);
		Parse(base, n, o0, NULL, NULL);
		CHECK(o2.value[i] == d.defaultValue && o2.fromFile[i] == 1);
		bool same = true;
		for (int k = 0; k < kCount; ++k)
			if (k != i && (o2.value[k] != o0.value[k] || o2.fromFile[k] != o0.fromFile[k])) same = false;
		CHECK(same);
		// the same value again: nothing to change
		char* again = (char*)1;
		size_t an = 5;
		CHECK(EditText(back, bn, d.key, dv, &again, &an, why, sizeof(why)) == kEditSame && again == NULL && an == 0);
		FreeBuffer(back);
		FreeBuffer(out);
		++done;
	}
	CHECK(done > 50 && replaced + inserted == done && inserted >= 1);
	printf("  shipped file: %d options set and set back (%d on their commented line, %d added as a line)\n", done, replaced,
	       inserted);
	// the text option: written in double quotes on its commented line, spaces kept
	char* out = NULL;
	size_t on = 0;
	char why[300];
	CHECK(EditText(base, n, "WindowTitlePrefix", "My game: ", &out, &on, why, sizeof(why)) == kEditDone);
	int changed = 0, added = 0, where = -1;
	CHECK(out && LineDiff(base, n, out, on, &changed, &added, &where) && changed == 1 &&
	      LineIs(out, on, where, "WindowTitlePrefix = \"My game: \""));
	Options o;
	Parse(out, on, o, NULL, NULL);
	CHECK(strcmp(o.WindowTitlePrefix(), "My game: ") == 0 && o.textFromFile[kWindowTitlePrefix] == 1);
	char* out2 = NULL;
	size_t on2 = 0;
	CHECK(EditText(out, on, "windowtitleprefix", "", &out2, &on2, why, sizeof(why)) == kEditDone);   // key case: any
	CHECK(out2 && LineIs(out2, on2, where, "WindowTitlePrefix = \"\""));
	Parse(out2, on2, o, NULL, NULL);
	CHECK(o.WindowTitlePrefix()[0] == 0 && o.textFromFile[kWindowTitlePrefix] == 1);
	FreeBuffer(out2);
	FreeBuffer(out);
	// refusals: nothing is given
	const char* badText[] = {"a\"b", "tab\there", "\x01"};
	for (int k = 0; k < 3; ++k)
	{
		char* x = (char*)1;
		size_t xn = 7;
		CHECK(EditText(base, n, "WindowTitlePrefix", badText[k], &x, &xn, why, sizeof(why)) == kEditBadValue && x == NULL &&
		      xn == 0 && why[0]);
	}
	HeapFree(GetProcessHeap(), 0, base);
}

void TestRefusals()
{
	size_t n = 0;
	char* base = DefaultText(&n);
	char why[300];
	struct Bad
	{
		const char* key;
		const char* value;
		EditStatus st;
		const char* says;
	};
	const Bad bad[] = {
		{"MaxFrameRate", "abc", kEditBadValue, "not a whole number from 0 to 1000"},
		{"MaxFrameRate", "1001", kEditBadValue, "not a whole number from 0 to 1000"},
		{"MaxFrameRate", "", kEditBadValue, "not a whole number"},
		{"MaxFrameRate", " 5", kEditBadValue, "not a whole number"},
		{"MaxFrameRate", "1234567890", kEditBadValue, "not a whole number"},
		{"BakedTileCameraRadius", "-2", kEditBadValue, "from -1 to 128"},
		{"NoSuchOption", "1", kEditUnknownKey, "no option is called 'NoSuchOption'"},
		{"", "1", kEditUnknownKey, "no option is called ''"},
		{"Renderer", "1", kEditUnknownKey, "no option"},
	};
	for (size_t k = 0; k < sizeof(bad) / sizeof(bad[0]); ++k)
	{
		char* x = (char*)1;
		size_t xn = 9;
		const EditStatus st = EditText(base, n, bad[k].key, bad[k].value, &x, &xn, why, sizeof(why));
		const bool ok = st == bad[k].st && x == NULL && xn == 0 && strstr(why, bad[k].says) != NULL;
		if (!ok) printf("  (%s = '%s': status %d, '%s')\n", bad[k].key, bad[k].value, (int)st, why);
		CHECK(ok);
	}
	// "+5" is a whole number to Parse: written in its plain form
	char* x = NULL;
	size_t xn = 0;
	CHECK(EditText(base, n, "MaxFrameRate", "+5", &x, &xn, why, sizeof(why)) == kEditDone);
	Options o;
	Parse(x, xn, o, NULL, NULL);
	CHECK(o.MaxFrameRate() == 5);
	int c = 0, a = 0, w = -1;
	CHECK(LineDiff(base, n, x, xn, &c, &a, &w) && LineIs(x, xn, w, "MaxFrameRate = 5"));
	FreeBuffer(x);
	HeapFree(GetProcessHeap(), 0, base);
}

// ---------------------------------------------------------------------------------------------- a hand-edited file
struct Case
{
	const char* name;
	const char* before;
	const char* key;
	const char* value;
	const char* after;   // the exact text expected
};

void TestHandEdited()
{
	const Case cases[] = {
		// LF line ends, a value with an inline comment and odd spacing: only the value changes
		{"lf, inline comment", "[Performance]\n  maxframerate=60   ; my cap\nRenderFrameJobs = 2\n", "MaxFrameRate", "30",
		 "[Performance]\n  maxframerate=30   ; my cap\nRenderFrameJobs = 2\n"},
		// a key set twice: the last line counts (Parse), so the last line is changed
		{"repeated key", "[Performance]\r\nMaxFrameRate = 60\r\nMaxFrameRate = 90\r\n", "MaxFrameRate", "30",
		 "[Performance]\r\nMaxFrameRate = 60\r\nMaxFrameRate = 30\r\n"},
		// a key in another section: honoured there by Parse, changed there
		{"other section", "[Renderer]\r\nMaxFrameRate = 60\r\n[Performance]\r\n", "MaxFrameRate", "30",
		 "[Renderer]\r\nMaxFrameRate = 30\r\n[Performance]\r\n"},
		// an empty value, and an empty value before a comment
		{"empty value", "[Performance]\r\nMaxFrameRate =\r\n", "MaxFrameRate", "30", "[Performance]\r\nMaxFrameRate = 30\r\n"},
		{"empty value, comment", "[Performance]\r\nMaxFrameRate = ; later\r\n", "MaxFrameRate", "30",
		 "[Performance]\r\nMaxFrameRate = 30 ; later\r\n"},
		// an unusable value is replaced
		{"bad value", "[Performance]\r\nMaxFrameRate = lots\r\n", "MaxFrameRate", "30", "[Performance]\r\nMaxFrameRate = 30\r\n"},
		// a value in quotes
		{"quoted number", "[Performance]\r\nMaxFrameRate = \"60\" # q\r\n", "MaxFrameRate", "30",
		 "[Performance]\r\nMaxFrameRate = 30 # q\r\n"},
		// commented with '#' and no spaces, in its home section
		{"hash comment", "[Performance]\r\n#MaxFrameRate=60\r\nRenderFrameJobs = 2\r\n", "MaxFrameRate", "30",
		 "[Performance]\r\nMaxFrameRate = 30\r\nRenderFrameJobs = 2\r\n"},
		// a commented line in another section and the home section present: a line added in the home section
		{"comment elsewhere", "[Renderer]\r\n; MaxFrameRate = 60\r\n[Performance]\r\nRenderFrameJobs = 2\r\n\r\n[Logs]\r\n",
		 "MaxFrameRate", "30",
		 "[Renderer]\r\n; MaxFrameRate = 60\r\n[Performance]\r\nRenderFrameJobs = 2\r\nMaxFrameRate = 30\r\n\r\n[Logs]\r\n"},
		// a commented line and no home section: that line is used
		{"comment, no home", "[Renderer]\r\n; MaxFrameRate = 60\r\n", "MaxFrameRate", "30",
		 "[Renderer]\r\nMaxFrameRate = 30\r\n"},
		// no line at all, the home section present and empty
		{"empty home", "[Performance]\r\n[Logs]\r\nKeepRuns = 5\r\n", "MaxFrameRate", "30",
		 "[Performance]\r\nMaxFrameRate = 30\r\n[Logs]\r\nKeepRuns = 5\r\n"},
		// no home section: added at the end; the last line had no line end
		{"no home, no last eol", "[Logs]\nKeepRuns = 5", "MaxFrameRate", "30",
		 "[Logs]\nKeepRuns = 5\n\n[Performance]\nMaxFrameRate = 30\n"},
		// an empty file
		{"empty file", "", "MaxFrameRate", "30", "[Performance]\r\nMaxFrameRate = 30\r\n"},
		// a byte order mark and CR line ends stay
		{"bom, cr", "\xEF\xBB\xBF[Performance]\rMaxFrameRate = 60\r", "MaxFrameRate", "0",
		 "\xEF\xBB\xBF[Performance]\rMaxFrameRate = 0\r"},
		// the text option: unquoted with a comment, the comment stays
		{"text unquoted", "[Shell]\r\nWindowTitlePrefix = abc ; mine\r\n", "WindowTitlePrefix", "x y",
		 "[Shell]\r\nWindowTitlePrefix = \"x y\" ; mine\r\n"},
		{"text quoted", "[Shell]\r\nWindowTitlePrefix = \"a;b\"  # mine\r\n", "WindowTitlePrefix", "",
		 "[Shell]\r\nWindowTitlePrefix = \"\"  # mine\r\n"},
		// lines Parse ignores or warns about stay as they are
		{"noise kept", "junk line\r\n[Nonsense]\r\nUnknown = 3\r\n[Performance\r\n[Performance]\r\n\tMaxFrameRate\t=\t60\t\r\n",
		 "MaxFrameRate", "45",
		 "junk line\r\n[Nonsense]\r\nUnknown = 3\r\n[Performance\r\n[Performance]\r\n\tMaxFrameRate\t=\t45\t\r\n"},
	};
	for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k)
	{
		const Case& c = cases[k];
		char* out = NULL;
		size_t on = 0;
		char why[300] = "";
		const EditStatus st = EditText(c.before, strlen(c.before), c.key, c.value, &out, &on, why, sizeof(why));
		const bool ok = st == kEditDone && out && on == strlen(c.after) && memcmp(out, c.after, on) == 0;
		if (!ok)
			printf("  (case '%s': status %d, why '%s', got '%.*s')\n", c.name, (int)st, why, out ? (int)on : 0,
			       out ? out : "");
		CHECK(ok);
		FreeBuffer(out);
	}
	// A key set twice where the last line cannot be used: the last line still counts, and gets the value.
	{
		const char* t = "[Performance]\r\nMaxFrameRate = 60\r\nMaxFrameRate = x\r\n";
		char* out = NULL;
		size_t on = 0;
		const char* want = "[Performance]\r\nMaxFrameRate = 60\r\nMaxFrameRate = 60\r\n";
		CHECK(EditText(t, strlen(t), "MaxFrameRate", "60", &out, &on, NULL, 0) == kEditDone && on == strlen(want) &&
		      memcmp(out, want, on) == 0);
		FreeBuffer(out);
	}
}

// ---------------------------------------------------------------------------------------------- the file part
void TestFiles()
{
	wchar_t path[MAX_PATH];
	PathIn(path, L"VP64Options.ini");
	size_t n = 0;
	char* base = DefaultText(&n);
	CHECK(WriteBytes(path, base, n));
	char why[300];
	static char got[70000];
	// a change: the file is the edit, no temporary file is left
	CHECK(WriteOption(path, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteDone && CountTmp() == 0);
	size_t gn = ReadBytes(path, got, sizeof(got));
	char* want = NULL;
	size_t wn = 0;
	CHECK(EditText(base, n, "FixSmoothWheel", "0", &want, &wn, NULL, 0) == kEditDone && gn == wn && memcmp(got, want, wn) == 0);
	FreeBuffer(want);
	Options o;
	CHECK(LoadFile(path, o, NULL, NULL, NULL) == kLoaded && o.value[kFixSmoothWheel] == 0 && o.fromFile[kFixSmoothWheel]);
	// the same value: nothing written (the file's time stays)
	FileStamp s0, s1;
	CHECK(StampOf(path, &s0));
	Sleep(20);
	CHECK(WriteOption(path, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteSame);
	CHECK(StampOf(path, &s1) && SameStamp(s0, s1));
	// unusable value and unknown key: reported, the file unchanged
	CHECK(WriteOption(path, "MaxFrameRate", "fast", why, sizeof(why)) == kWriteBadValue && strstr(why, "MaxFrameRate"));
	CHECK(WriteOption(path, "NoSuch", "1", why, sizeof(why)) == kWriteUnknownKey);
	CHECK(StampOf(path, &s1) && SameStamp(s0, s1) && CountTmp() == 0);
	// an unwritable (read-only) file: reported, unchanged, no temporary file left
	CHECK(SetFileAttributesW(path, FILE_ATTRIBUTE_READONLY));
	const WriteStatus ro = WriteOption(path, "FixSmoothWheel", "1", why, sizeof(why));
	CHECK(ro == kWriteFailed && strstr(why, "cannot be swapped in") && strstr(why, "read-only"));
	if (ro != kWriteFailed) printf("  (read-only: %s, %s)\n", WriteStatusName(ro), why);
	CHECK(CountTmp() == 0);
	SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
	CHECK(ReadBytes(path, got, sizeof(got)) == gn && LoadFile(path, o, NULL, NULL, NULL) == kLoaded &&
	      o.value[kFixSmoothWheel] == 0);
	// an unwritable folder for the temporary file: a path in a folder that does not exist
	wchar_t deep[MAX_PATH];
	PathIn(deep, L"no-such-folder\\VP64Options.ini");
	CHECK(WriteOption(deep, "FixSmoothWheel", "1", why, sizeof(why)) == kWriteNoFile && strstr(why, "does not exist"));
	// a file locked for writing by another program (no sharing): it cannot be replaced; reported, unchanged
	{
		HANDLE lock = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		CHECK(lock != INVALID_HANDLE_VALUE);
		const WriteStatus st = WriteOption(path, "FixSmoothWheel", "1", why, sizeof(why));
		CHECK(st == kWriteFailed || st == kWriteNoFile);
		CloseHandle(lock);
		CHECK(CountTmp() == 0 && LoadFile(path, o, NULL, NULL, NULL) == kLoaded && o.value[kFixSmoothWheel] == 0);
	}
	// too large: not read, nothing written
	{
		wchar_t big[MAX_PATH];
		PathIn(big, L"big.ini");
		static char junk[kMaxFileBytes + 10];
		memset(junk, ';', sizeof(junk));
		CHECK(WriteBytes(big, junk, sizeof(junk)));
		CHECK(WriteOption(big, "FixSmoothWheel", "1", why, sizeof(why)) == kWriteNoFile && strstr(why, "larger"));
		DeleteFileW(big);
	}
	// a UTF-16LE file (Notepad's "Unicode") is written back as UTF-16LE
	{
		wchar_t u16[MAX_PATH];
		PathIn(u16, L"u16.ini");
		const wchar_t w[] = L"\xFEFF[Extras]\r\nFixSmoothWheel = 1\r\n; caf\x00E9\r\n";
		CHECK(WriteBytes(u16, w, sizeof(w) - sizeof(wchar_t)));
		CHECK(WriteOption(u16, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteDone);
		const wchar_t w2[] = L"\xFEFF[Extras]\r\nFixSmoothWheel = 0\r\n; caf\x00E9\r\n";
		CHECK(ReadBytes(u16, got, sizeof(got)) == sizeof(w2) - sizeof(wchar_t) && memcmp(got, w2, sizeof(w2) - sizeof(wchar_t)) == 0);
		CHECK(LoadFile(u16, o, NULL, NULL, NULL) == kLoaded && o.value[kFixSmoothWheel] == 0);
		DeleteFileW(u16);
	}
	CHECK(CountTmp() == 0);
	// ReadText's statuses
	{
		FileText ft;
		CHECK(ReadText(deep, &ft) == kMissing && ft.text == NULL);
		CHECK(ReadText(path, &ft) == kLoaded && ft.text && ft.len == gn && !ft.utf16 && ft.text[ft.len] == 0);
		FreeText(&ft);
		CHECK(ft.text == NULL);
		wchar_t be[MAX_PATH];
		PathIn(be, L"be.ini");
		CHECK(WriteBytes(be, "\xFE\xFF\0[", 4));
		CHECK(ReadText(be, &ft) == kUnreadable);
		DeleteFileW(be);
	}
	DeleteFileW(path);
	HeapFree(GetProcessHeap(), 0, base);
}

// ---------------------------------------------------------------------------------------------- a held file (ticket 5935)
// The writer's clock is this one: time passes only in its waits, and what another program does happens in the wait named,
// so no case hangs on the machine's speed.
DWORD g_now = 5000;
int g_waits = 0, g_actAt = 0, g_actAgainAt = 0;
DWORD g_waited = 0;
void (*g_act)() = NULL;
HANDLE g_held = INVALID_HANDLE_VALUE;
wchar_t g_heldPath[MAX_PATH];

DWORD FakeNow() { return g_now; }
void FakeWait(DWORD ms)
{
	g_now += ms;
	g_waited += ms;
	++g_waits;
	if (g_act && (g_waits == g_actAt || g_waits == g_actAgainAt)) g_act();
}

void NewCase(void (*act)(), int at, int againAt)
{
	g_now += 60000;   // long after the case before: the whole bound again
	g_waits = 0;
	g_waited = 0;
	g_act = act;
	g_actAt = at;
	g_actAgainAt = againAt;
}

bool Hold(DWORD access, DWORD share)
{
	g_held = CreateFileW(g_heldPath, access, share, NULL, OPEN_EXISTING, 0, NULL);
	return g_held != INVALID_HANDLE_VALUE;
}

void LetGo()
{
	if (g_held != INVALID_HANDLE_VALUE) CloseHandle(g_held);
	g_held = INVALID_HANDLE_VALUE;
}

DWORD WINAPI LetGoThread(void*)
{
	LetGo();
	return 0;
}

void LetGoOnAnotherThread()
{
	HANDLE t = CreateThread(NULL, 0, LetGoThread, NULL, 0, NULL);
	CHECK(t != NULL);
	if (!t) return;
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
}

// The holder writes a line at the end of the file it holds: another size, so another stamp whatever the clock's tick.
void HolderAppends()
{
	DWORD put = 0;
	SetFilePointer(g_held, 0, NULL, FILE_END);
	CHECK(WriteFile(g_held, "; theirs\r\n", 10, &put, NULL) && put == 10);
}

void HolderAppendsAndLetsGo()
{
	HolderAppends();
	LetGo();
}

bool SetRights(const wchar_t* path, const wchar_t* sddl)
{
	PSECURITY_DESCRIPTOR sd = NULL;
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, NULL)) return false;
	const BOOL ok = SetFileSecurityW(path, DACL_SECURITY_INFORMATION, sd);
	LocalFree(sd);
	return ok != 0;
}

void TestHeldFile()
{
	const char base[] = "[Extras]\r\nFixSmoothWheel = 1\r\n";
	const char off[] = "[Extras]\r\nFixSmoothWheel = 0\r\n";
	const size_t bn = sizeof(base) - 1;
	const char* const refused = "the new file cannot be swapped in (error 5: the file is read-only or locked)";
	const DWORD readers = FILE_SHARE_READ | FILE_SHARE_WRITE;   // no FILE_SHARE_DELETE: the swap gives error 5
	char got[200], why[300];
	PathIn(g_heldPath, L"held.ini");
	DWORD (*const realNow)() = g_swapNow;
	void (*const realWait)(DWORD) = g_swapWait;
	g_swapNow = FakeNow;
	g_swapWait = FakeWait;

	// let go on another thread 200 ms after the first try: written
	CHECK(WriteBytes(g_heldPath, base, bn) && Hold(GENERIC_READ, readers));
	NewCase(LetGoOnAnotherThread, 4, 0);
	WriteStatus st = WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why));
	if (st != kWriteDone) printf("  (held for a moment: %s, %s)\n", WriteStatusName(st), why);
	CHECK(st == kWriteDone && g_waits == 4 && g_waited == 200);
	LetGo();
	CHECK(ReadBytes(g_heldPath, got, sizeof(got)) == bn && memcmp(got, off, bn) == 0 && CountTmp() == 0);

	// let go in the last step: the try after it still counts
	CHECK(WriteBytes(g_heldPath, base, bn) && Hold(GENERIC_READ, readers));
	NewCase(LetGo, 10, 0);
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteDone && g_waited == 500);
	LetGo();

	// held past the bound: today's sentence after 500 ms, the file as it was, no temporary file
	CHECK(WriteBytes(g_heldPath, base, bn) && Hold(GENERIC_READ, readers));
	NewCase(NULL, 0, 0);
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && strcmp(why, refused) == 0);
	CHECK(g_waits == 10 && g_waited == 500 && CountTmp() == 0);
	// "All options back to the shipped values" with the file held all the while: one call per option, one bound for all of
	// them, and every one says that it was refused and why
	NewCase(NULL, 0, 0);
	int asked = 0, told = 0;
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0]) continue;
		char v[16];
		_snprintf_s(v, sizeof(v), _TRUNCATE, "%d", i == kFixSmoothWheel ? 0 : d.defaultValue);
		++asked;
		if (WriteOption(g_heldPath, d.key, v, why, sizeof(why)) == kWriteFailed && strcmp(why, refused) == 0) ++told;
		g_now += 30;   // the work of a call: the run is longer than the rest that earns a new bound
	}
	CHECK(asked > 50 && told == asked && g_waited == 500 && CountTmp() == 0);
	CHECK(ReadBytes(g_heldPath, got, sizeof(got)) == bn && memcmp(got, base, bn) == 0);
	// the player's next click, a second after the last refusal: the whole bound again; sooner: refused at the first try
	g_now += 900;
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && g_waited == 500);
	g_now += 1000;
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && g_waited == 1000);
	g_now += 1000;
	g_waits = 0;
	g_act = LetGo;
	g_actAt = 9;   // 450 ms: only a whole bound reaches it
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteDone && g_waited == 1450);
	LetGo();
	CHECK(WriteBytes(g_heldPath, base, bn));

	// read-only: refused without a wait, held or not
	for (int held = 0; held < 2; ++held)
	{
		CHECK(SetFileAttributesW(g_heldPath, FILE_ATTRIBUTE_READONLY));
		if (held) CHECK(Hold(GENERIC_READ, readers));
		NewCase(NULL, 0, 0);
		CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && strcmp(why, refused) == 0);
		CHECK(g_waits == 0 && CountTmp() == 0);
		LetGo();
		SetFileAttributesW(g_heldPath, FILE_ATTRIBUTE_NORMAL);
		CHECK(ReadBytes(g_heldPath, got, sizeof(got)) == bn && memcmp(got, base, bn) == 0);
	}

	// a file this user may read and write but not replace (no DELETE on it, no DELETE_CHILD on its folder): no wait either
	{
		wchar_t dir[MAX_PATH], f[MAX_PATH];
		PathIn(dir, L"no-rights");
		PathIn(f, L"no-rights\\VP64Options.ini");
		CreateDirectoryW(dir, NULL);
		CHECK(WriteBytes(f, base, bn));
		CHECK(SetRights(dir, L"D:P(D;;0x40;;;WD)(A;OICI;FA;;;WD)") && SetRights(f, L"D:P(D;;0x10000;;;WD)(A;;FA;;;WD)"));
		NewCase(NULL, 0, 0);
		CHECK(WriteOption(f, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && strcmp(why, refused) == 0);
		CHECK(g_waits == 0);
		CHECK(SetRights(dir, L"D:P(A;OICI;FA;;;WD)") && SetRights(f, L"D:P(A;;FA;;;WD)"));
		CHECK(ReadBytes(f, got, sizeof(got)) == bn && memcmp(got, base, bn) == 0);
		CHECK(DeleteFileW(f) && RemoveDirectoryW(dir));   // empty: no temporary file was left
	}

	// the holder changes the file during the wait: read again, the change goes on top of theirs
	CHECK(Hold(GENERIC_READ | GENERIC_WRITE, readers));
	NewCase(HolderAppendsAndLetsGo, 2, 0);
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteDone && g_waits == 2);
	LetGo();
	CHECK(ReadBytes(g_heldPath, got, sizeof(got)) == bn + 10 && memcmp(got, off, bn) == 0 &&
	      memcmp(got + bn, "; theirs\r\n", 10) == 0 && CountTmp() == 0);

	// it changes again during the second wait: raced, theirs stays
	CHECK(WriteBytes(g_heldPath, base, bn) && Hold(GENERIC_READ | GENERIC_WRITE, readers));
	NewCase(HolderAppends, 2, 4);
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteRaced && g_waits == 4 &&
	      strstr(why, "changed while"));
	LetGo();
	CHECK(ReadBytes(g_heldPath, got, sizeof(got)) == bn + 20 && memcmp(got, base, bn) == 0 && CountTmp() == 0);

	// the real clock: a lower limit only (how much longer a busy machine takes is not a fault)
	g_swapNow = realNow;
	g_swapWait = realWait;
	CHECK(WriteBytes(g_heldPath, base, bn) && Hold(GENERIC_READ, readers));
	const DWORD t0 = GetTickCount();
	CHECK(WriteOption(g_heldPath, "FixSmoothWheel", "0", why, sizeof(why)) == kWriteFailed && strcmp(why, refused) == 0);
	const DWORD took = GetTickCount() - t0;
	printf("  held file, real clock: refused after %lu ms\n", took);
	CHECK(took >= 500);
	LetGo();
	DeleteFileW(g_heldPath);
}

// ---------------------------------------------------------------------------------------------- the live read
void TestLiveCompare()
{
	Options inForce;
	inForce.SetDefaults();
	LiveResult* r = (LiveResult*)HeapAlloc(GetProcessHeap(), 0, sizeof(LiveResult));
	// the default file: nothing changes
	size_t n = 0;
	char* base = DefaultText(&n);
	LiveCompare(inForce, base, n, r, NULL, NULL);
	CHECK(r->nChanged == 0 && r->nKept == 0 && r->warnings == 0 && CountChanges(inForce, r->next) == 0);
	// one change, a kept unusable value, a text change
	const char* t1 = "[Performance]\r\nMaxFrameRate = 30\r\nRenderFrameJobs = lots\r\n[Shell]\r\nWindowTitlePrefix = \"T \"\r\n";
	inForce.value[kRenderFrameJobs] = 3;   // in force (from an earlier revision), not the default
	inForce.fromFile[kRenderFrameJobs] = 1;
	LiveCompare(inForce, t1, strlen(t1), r, NULL, NULL);
	CHECK(r->nChanged == 2 && r->changed[kMaxFrameRate] && r->next.MaxFrameRate() == 30 && r->textChanged[kWindowTitlePrefix] &&
	      strcmp(r->next.WindowTitlePrefix(), "T ") == 0);
	CHECK(r->nKept == 1 && r->kept[kRenderFrameJobs] && r->next.RenderFrameJobs() == 3 && r->next.fromFile[kRenderFrameJobs] &&
	      r->warnings == 1);
	char line[1024];
	DescribeChanges(inForce, r->next, line, sizeof(line));
	CHECK(strstr(line, "[Performance] MaxFrameRate 0 -> 30 (A)") && strstr(line, "[Shell] WindowTitlePrefix \"[VP64] \" -> \"T \" (A)"));
	// commented out by hand: back to the default (a change), not kept
	Options cur = r->next;
	const char* t2 = "[Performance]\r\n; MaxFrameRate = 30\r\n";
	LiveCompare(cur, t2, strlen(t2), r, NULL, NULL);
	CHECK(r->changed[kMaxFrameRate] && r->next.MaxFrameRate() == Definition(kMaxFrameRate).defaultValue &&
	      !r->next.fromFile[kMaxFrameRate]);
	CHECK(r->changed[kRenderFrameJobs] && r->next.RenderFrameJobs() == Definition(kRenderFrameJobs).defaultValue);
	CHECK(r->textChanged[kWindowTitlePrefix] && strcmp(r->next.WindowTitlePrefix(), "[VP64] ") == 0 && r->nKept == 0);
	// a broken file: binary bytes, lines Parse cannot read; the values that have a usable line are taken, the rest
	// default; an unusable text value is kept
	cur = inForce;
	strcpy_s(cur.text[kWindowTitlePrefix], sizeof(cur.text[0]), "Mine ");
	const char t3[] = "\x01\x02garbage\r\n[Performance\r\n=5\r\nMaxFrameRate = 90\r\n[Shell]\r\nWindowTitlePrefix = \"open\r\n";
	LiveCompare(cur, t3, sizeof(t3) - 1, r, NULL, NULL);
	CHECK(r->next.MaxFrameRate() == 90 && r->textKept[kWindowTitlePrefix] && strcmp(r->next.WindowTitlePrefix(), "Mine ") == 0 &&
	      r->warnings >= 4);
	// no text at all (an empty file, white space, a byte order mark, zero bytes): an unfinished file (ticket 5912): every
	// value in force stays
	const char* const blank[] = {NULL, "", " \t\r\n\r\n", "\xEF\xBB\xBF", "\xEF\xBB\xBF\r\n", "\0\0\0"};
	const size_t blankLen[] = {0, 0, 6, 3, 5, 3};
	for (int k = 0; k < 6; ++k)
	{
		LiveCompare(cur, blank[k], blankLen[k], r, NULL, NULL);
		CHECK(r->blank && r->nChanged == 0 && r->nKept == 0 && r->warnings == 0 && CountChanges(cur, r->next) == 0 &&
		      r->next.RenderFrameJobs() == 3 && r->next.fromFile[kRenderFrameJobs]);
	}
	// anything else is a file: comments only give the defaults (docs/OPTIONS.md), a byte order mark cut off too
	LiveCompare(cur, "; all off\r\n", 11, r, NULL, NULL);
	CHECK(!r->blank && r->nKept == 0 && r->next.RenderFrameJobs() == Definition(kRenderFrameJobs).defaultValue);
	CHECK(!BlankText("\xEF\xBB", 2) && !BlankText(" x", 2) && BlankText(NULL, 0));
	// KeysPresent: an active line in any section, whatever its value; not a commented one
	unsigned char p[kCount], tp[kTextCount];
	const char* t4 = "MaxFrameRate = x\r\n[Logs]\r\n; KeepRuns = 3\r\nAiUpdateTickMs=\r\n[Shell]\r\nwindowtitleprefix = 1\r\n";
	KeysPresent(t4, strlen(t4), p, tp);
	int np = 0;
	for (int i = 0; i < kCount; ++i) np += p[i];
	CHECK(np == 2 && p[kMaxFrameRate] && p[kAiUpdateTickMs] && !p[kKeepRuns] && tp[kWindowTitlePrefix]);
	HeapFree(GetProcessHeap(), 0, base);
	HeapFree(GetProcessHeap(), 0, r);
}

// ---------------------------------------------------------------------------------------------- the message
void TestMessage()
{
	Options a;
	a.SetDefaults();
	a.value[kMaxFrameRate] = 45;
	a.fromFile[kMaxFrameRate] = 1;
	a.value[kFixSmoothWheel] = 0;
	strcpy_s(a.text[kWindowTitlePrefix], sizeof(a.text[0]), "x;y ");
	a.textFromFile[kWindowTitlePrefix] = 1;
	const size_t n = EncodeLive(a, 7, NULL, 0);
	CHECK(n > 100 && n <= (size_t)kLiveMsgMax);
	printf("  message: %u bytes for %d options\n", (unsigned)n, (int)kCount);
	static unsigned char buf[kLiveMsgMax];
	CHECK(EncodeLive(a, 7, buf, sizeof(buf)) == n);
	Options base, out;
	base.SetDefaults();
	unsigned rev = 0, nw = 99;
	char why[200];
	CHECK(DecodeLive(buf, n, base, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && rev == 7 && nw == 0);
	CHECK(memcmp(out.value, a.value, sizeof(a.value)) == 0 && memcmp(out.fromFile, a.fromFile, sizeof(a.fromFile)) == 0 &&
	      strcmp(out.WindowTitlePrefix(), "x;y ") == 0 && out.textFromFile[kWindowTitlePrefix] == 1);
	CHECK(CountChanges(base, out) == 3);
	// refusals: out is base, false, why says it
	Options pre;
	pre.SetDefaults();
	pre.value[kMaxFrameRate] = 12;
	CHECK(!DecodeLive(buf, n - 1, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && out.MaxFrameRate() == 12 &&
	      strstr(why, "truncated"));
	static unsigned char longer[kLiveMsgMax + 4];
	memcpy(longer, buf, n);
	longer[n] = 0;
	CHECK(!DecodeLive(longer, n + 1, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && strstr(why, "after the end"));
	unsigned char bad[16];
	memcpy(bad, buf, 16);
	bad[0] ^= 1;
	CHECK(!DecodeLive(bad, 16, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && strstr(why, "not an options message"));
	memcpy(bad, buf, 16);
	bad[4] = 9;
	CHECK(!DecodeLive(bad, 16, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && strstr(why, "format 9"));
	CHECK(!DecodeLive(NULL, 0, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && strstr(why, "too short"));
	// a value out of range in the message: the value before is kept, a warning
	{
		static unsigned char m[kLiveMsgMax];
		memcpy(m, buf, n);
		// find "MaxFrameRate" and set its value to 5000
		size_t at = 0;
		for (size_t i = 0; i + 12 < n; ++i)
			if (m[i] == 12 && memcmp(m + i + 1, "MaxFrameRate", 12) == 0) at = i + 13;
		CHECK(at > 0);
		m[at] = 0x88;
		m[at + 1] = 0x13;   // 5000
		CHECK(DecodeLive(m, n, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && out.MaxFrameRate() == 12 && nw == 1);
		// an unknown key (the name changed): ignored with a warning, and the option it was is "not in the message"
		m[at - 12] = 'Q';
		CHECK(DecodeLive(m, n, pre, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && out.MaxFrameRate() == 12 && nw == 2);
	}
	// revisions round-trip through any value
	const unsigned revs[] = {0u, 1u, 2u, 65536u, 0xFFFFFFFFu};
	for (size_t k = 0; k < 5; ++k)
	{
		EncodeLive(a, revs[k], buf, sizeof(buf));
		CHECK(DecodeLive(buf, n, base, &out, &rev, NULL, NULL, &nw, why, sizeof(why)) && rev == revs[k]);
	}
	// DescribeChanges: none
	char line[64];
	DescribeChanges(a, a, line, sizeof(line));
	CHECK(strcmp(line, "no value changed") == 0);
	// a buffer too small still counts the full length (as snprintf)
	CHECK(DescribeChanges(base, a, line, sizeof(line)) > sizeof(line) && strlen(line) == sizeof(line) - 1);
}
}  // namespace

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		printf("usage: test_ini_writer <scratch folder> [--expect-fail]\n");
		return 2;
	}
	g_deliberate = argc > 2 && strcmp(argv[2], "--expect-fail") == 0;
	if (MultiByteToWideChar(CP_ACP, 0, argv[1], -1, g_scratch, MAX_PATH) <= 0) return 2;
	CreateDirectoryW(g_scratch, NULL);
	printf("vp64 ini writer tests (%d-bit)\n", (int)(sizeof(void*) * 8));
	TestShippedRoundTrip();
	TestRefusals();
	TestHandEdited();
	TestFiles();
	TestHeldFile();
	TestLiveCompare();
	TestMessage();
	if (g_deliberate) CHECK(!"the deliberate failure");
	printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
