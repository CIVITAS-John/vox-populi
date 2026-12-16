// test_mp_digest.cpp - host test of the server's turn digest (ticket 5431, epic 5393 T4a, oracle 3). No game, no DLL.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Built by run_mp_digest_test.py with server/src/srv_mp_digest.cpp and /DSRV_MP_DIGEST_NO_DLL: the digest's pure core
// (hash, fixed object order, line and dump formats) and its gate (server.cfg mp_turn_digest, the files in the working
// folder) run against a fake source. SrvCfgInt and SrvLog are stubs here. Prints "<n> passed, <m> failed".
#include "srv_mp_digest.h"
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include <initializer_list>

using namespace SrvMpDigest;

// ---- stubs of the server functions srv_mp_digest.cpp uses ---------------------------------------------------------
static int g_cfgValue = 0;     // what server.cfg says for mp_turn_digest
static int g_cfgReads = 0;     // SrvCfgInt calls for that key
static int g_logLines = 0;     // SrvLog lines
int SrvCfgInt(const char* szKey, int iDefault)
{
	if (strcmp(szKey, "mp_turn_digest") == 0)
	{
		++g_cfgReads;
		return g_cfgValue;
	}
	return iDefault;
}
void SrvLog(const char* szFormat, ...)
{
	++g_logLines;
	va_list ap;
	va_start(ap, szFormat);
	printf("  [server.log] ");
	vprintf(szFormat, ap);
	printf("\n");
	va_end(ap);
}

// ---- a tiny check harness -----------------------------------------------------------------------------------------
static int g_pass = 0, g_fail = 0;
#define CHECK(cond)                                                                                  \
	do                                                                                               \
	{                                                                                                \
		if (cond)                                                                                    \
			++g_pass;                                                                                \
		else                                                                                         \
		{                                                                                            \
			++g_fail;                                                                                \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                   \
		}                                                                                            \
	} while (0)

static std::string Bytes(const char* s) { return std::string(s); }
static std::string Bytes(const void* p, size_t n) { return std::string(static_cast<const char*>(p), n); }

static Object Obj(int owner, int id, std::initializer_list<std::string> vars)
{
	Object o;
	o.owner = owner;
	o.id = id;
	o.vars.assign(vars.begin(), vars.end());
	return o;
}

// DigestKind sorts its vector in place; this digests a copy.
static KindDigest DigestCopy(int kind, std::vector<Object> v) { return DigestKind(kind, v); }

// A fake game: every kind's objects, in a collection order the test chooses. Counts its calls (the "no state touched"
// and "nothing read when off" checks).
class FakeSource : public Source
{
public:
	std::vector<Object> objs[kKindCount];
	int calls;
	FakeSource() : calls(0) {}
	virtual bool Collect(int kind, std::vector<Object>& out)
	{
		++calls;
		out = objs[kind];
		return true;
	}
};

static FakeSource MakeGame(bool reversed)
{
	FakeSource g;
	g.objs[kPlayers].push_back(Obj(-1, 0, {Bytes("\x01\x00\x00\x00", 4), Bytes("\x05\x00\x00\x00", 4)}));
	g.objs[kPlayers].push_back(Obj(-1, 1, {Bytes("\x02\x00\x00\x00", 4), Bytes("\x06\x00\x00\x00", 4)}));
	g.objs[kPlayers].push_back(Obj(-1, 63, {Bytes("\x00\x00\x00\x00", 4), Bytes("", 0)}));
	g.objs[kCities].push_back(Obj(0, 8193, {Bytes("abc"), Bytes("d")}));
	g.objs[kCities].push_back(Obj(1, 8192, {Bytes("xyz"), Bytes("")}));
	g.objs[kCities].push_back(Obj(0, 8192, {Bytes("qq"), Bytes("r")}));
	g.objs[kUnits].push_back(Obj(0, 16384, {Bytes("u1")}));
	g.objs[kUnits].push_back(Obj(63, 16385, {Bytes("u2")}));
	for (int i = 0; i < 6; ++i)
		g.objs[kPlots].push_back(Obj(-1, i, {std::string(1, (char)('A' + i))}));
	const unsigned long long seed = 0x0123456789ABCDEFull;
	g.objs[kRandom].push_back(Obj(-1, 0, {Bytes(&seed, sizeof(seed))}));
	if (reversed)
		for (int k = 0; k < kKindCount; ++k)
			std::reverse(g.objs[k].begin(), g.objs[k].end());
	return g;
}

static std::string ReadFile(const char* name)
{
	std::string s;
	FILE* f = _fsopen(name, "rb", _SH_DENYNO);  // the digest still holds it open for writing (_SH_DENYWR)
	if (!f)
		return s;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		s.append(buf, n);
	fclose(f);
	return s;
}

static bool Exists(const char* name) { return GetFileAttributesA(name) != INVALID_FILE_ATTRIBUTES; }

// A fresh, empty working folder for one gate case (the digest writes into the working folder, as into the run folder).
static std::string g_root;
static int g_caseNo = 0;
static void FreshFolder(const char* what)
{
	char dir[MAX_PATH];
	sprintf_s(dir, "%s\\case%02d-%s", g_root.c_str(), ++g_caseNo, what);
	CreateDirectoryA(dir, NULL);
	SetCurrentDirectoryA(dir);
}

static int CountLines(const std::string& s, const char* prefix)
{
	int n = 0;
	size_t at = 0;
	const size_t len = strlen(prefix);
	while (at < s.size())
	{
		size_t end = s.find('\n', at);
		if (end == std::string::npos) end = s.size();
		if (s.compare(at, len, prefix) == 0) ++n;
		at = end + 1;
	}
	return n;
}

// ---- the cases ----------------------------------------------------------------------------------------------------
static void TestFnv()
{
	// FNV-1a 64-bit reference values (the algorithm's published test vectors).
	CHECK(Fnv1a64("", 0) == 0xcbf29ce484222325ull);
	CHECK(Fnv1a64("a", 1) == 0xaf63dc4c8601ec8cull);
	CHECK(Fnv1a64("foobar", 6) == 0x85944171f73967e8ull);
	// chaining: hashing in two parts equals hashing at once
	CHECK(Fnv1a64("bar", 3, Fnv1a64("foo", 3)) == Fnv1a64("foobar", 6));
}

static void TestKindNames()
{
	CHECK(strcmp(KindName(kPlayers), "players") == 0);
	CHECK(strcmp(KindName(kCities), "cities") == 0);
	CHECK(strcmp(KindName(kUnits), "units") == 0);
	CHECK(strcmp(KindName(kPlots), "plots") == 0);
	CHECK(strcmp(KindName(kRandom), "random") == 0);
	CHECK(strcmp(KindName(kKindCount), "?") == 0);
}

static void TestOrderIndependence()
{
	FakeSource a = MakeGame(false), b = MakeGame(true);
	for (int k = 0; k < kKindCount; ++k)
	{
		const KindDigest da = DigestKind(k, a.objs[k]);
		const KindDigest db = DigestKind(k, b.objs[k]);
		CHECK(da.kind == k);
		CHECK(da.count == (uint64_t)a.objs[k].size());
		CHECK(da.count == db.count);
		CHECK(da.hash == db.hash);
	}
	// every permutation of the three cities gives one hash
	std::vector<Object> c = MakeGame(false).objs[kCities];
	std::sort(c.begin(), c.end(), [](const Object& x, const Object& y) { return x.id * 100 + x.owner < y.id * 100 + y.owner; });
	const uint64_t h0 = DigestCopy(kCities, c).hash;
	int perms = 0, same = 0;
	do
	{
		++perms;
		if (DigestCopy(kCities, c).hash == h0) ++same;
	} while (std::next_permutation(c.begin(), c.end(),
	                               [](const Object& x, const Object& y) { return x.id * 100 + x.owner < y.id * 100 + y.owner; }));
	CHECK(perms == 6);
	CHECK(same == 6);
	// DigestKind leaves the objects in the fixed order: owner, then id
	std::vector<Object> d = MakeGame(true).objs[kCities];
	DigestKind(kCities, d);
	CHECK(d[0].owner == 0 && d[0].id == 8192);
	CHECK(d[1].owner == 0 && d[1].id == 8193);
	CHECK(d[2].owner == 1 && d[2].id == 8192);
}

static void TestSensitivity()
{
	const std::vector<Object> base = MakeGame(false).objs[kCities];
	const uint64_t h = DigestCopy(kCities, base).hash;
	{   // one byte of one value
		std::vector<Object> v = base;
		v[0].vars[0][1] ^= 1;
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // two values of one object swapped
		std::vector<Object> v = base;
		std::swap(v[0].vars[0], v[0].vars[1]);
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // a byte moved from one value to the next (the lengths are hashed)
		std::vector<Object> v = base;
		v[0].vars[0] = "ab";
		v[0].vars[1] = "cd";
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // another object id
		std::vector<Object> v = base;
		v[1].id += 1;
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // another owner
		std::vector<Object> v = base;
		v[1].owner = 2;
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // the values of two objects swapped (who holds a value matters)
		std::vector<Object> v = base;
		std::swap(v[0].vars, v[2].vars);
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // one object fewer
		std::vector<Object> v = base;
		v.pop_back();
		const KindDigest d = DigestKind(kCities, v);
		CHECK(d.count == 2);
		CHECK(d.hash != h);
	}
	{   // one variable more (an empty one)
		std::vector<Object> v = base;
		v[0].vars.push_back(std::string());
		CHECK(DigestKind(kCities, v).hash != h);
	}
	{   // the same contents in another kind
		CHECK(DigestCopy(kUnits, base).hash != h);
	}
	// empty kinds: count 0, a fixed hash per kind, and the kinds differ
	std::vector<Object> none;
	const KindDigest e1 = DigestKind(kPlots, none), e2 = DigestKind(kPlots, none), e3 = DigestKind(kUnits, none);
	CHECK(e1.count == 0 && e1.hash == e2.hash && e1.hash != e3.hash);
	// objects with no variables (a single-player archive) still count and are told apart by id
	std::vector<Object> p1, p2;
	p1.push_back(Obj(-1, 0, {}));
	p1.push_back(Obj(-1, 1, {}));
	p2.push_back(Obj(-1, 0, {}));
	p2.push_back(Obj(-1, 2, {}));
	const KindDigest q1 = DigestKind(kPlayers, p1), q2 = DigestKind(kPlayers, p2);
	CHECK(q1.count == 2 && q2.count == 2 && q1.hash != q2.hash);
}

static void TestNoPointers()
{
	// Equal contents held in different memory give one hash (nothing of an address enters it).
	std::vector<Object>* a = new std::vector<Object>(MakeGame(false).objs[kUnits]);
	std::vector<char> pad(4096, 'x');
	std::vector<Object>* b = new std::vector<Object>(MakeGame(false).objs[kUnits]);
	CHECK(&(*a)[0] != &(*b)[0]);
	CHECK(DigestKind(kUnits, *a).hash == DigestKind(kUnits, *b).hash);
	delete a;
	delete b;
}

static void TestLineFormat()
{
	KindDigest d;
	d.kind = kCities;
	d.count = 3;
	d.hash = 0x00ab0000cd0000efull;
	CHECK(Line(12, d) == "12\tcities\t3\t00ab0000cd0000ef\n");
	d.kind = kRandom;
	d.count = 1;
	d.hash = 0xffffffffffffffffull;
	CHECK(Line(0, d) == "0\trandom\t1\tffffffffffffffff\n");
}

static void TestDumpFormat()
{
	CHECK(ObjectText(kPlayers, Obj(-1, 7, {})) == "7");
	CHECK(ObjectText(kCities, Obj(3, 8193, {})) == "3.8193");
	CHECK(ObjectText(kUnits, Obj(63, 16385, {})) == "63.16385");
	CHECK(ObjectText(kPlots, Obj(-1, 1077, {})) == "1077");
	CHECK(ObjectText(kRandom, Obj(-1, 0, {})) == "0");
	std::string out;
	AppendDump(out, 5, kCities, Obj(2, 8192, {Bytes("\x00\x01\xff", 3), std::string(), Bytes("A")}));
	CHECK(out == "5\tcities\t2.8192\tn\t3\n"
	             "5\tcities\t2.8192\t0\t0001ff\n"
	             "5\tcities\t2.8192\t1\t\n"
	             "5\tcities\t2.8192\t2\t41\n");
	std::string out2;
	AppendDump(out2, 9, kPlayers, Obj(-1, 4, {}));
	CHECK(out2 == "9\tplayers\t4\tn\t0\n");
}

static void TestModeValues()
{
	CHECK(ModeFromValue(0) == 0);
	CHECK(ModeFromValue(1) == 1);
	CHECK(ModeFromValue(2) == 2);
	CHECK(ModeFromValue(3) == 0);
	CHECK(ModeFromValue(-1) == 0);
	CHECK(ModeFromValue(1000) == 0);
}

// Key off (0, the default): nothing read from the game, no file, no log line, the fake game unchanged.
static void TestKeyOff()
{
	FreshFolder("off");
	ResetForTest();
	g_cfgValue = 0;
	g_cfgReads = 0;
	g_logLines = 0;
	FakeSource g = MakeGame(false);
	const FakeSource before = g;
	for (int t = 10; t < 15; ++t)
		TurnWith(g, t);
	CHECK(g.calls == 0);
	CHECK(!Exists(kDigestFile));
	CHECK(!Exists(kDumpFile));
	CHECK(!Exists(kCostFile));
	CHECK(g_logLines == 0);
	CHECK(g_cfgReads == 1);  // read once; after that the off path is one check of a cached value
	for (int k = 0; k < kKindCount; ++k)
	{
		CHECK(g.objs[k].size() == before.objs[k].size());
		for (size_t i = 0; i < g.objs[k].size() && i < before.objs[k].size(); ++i)
			CHECK(g.objs[k][i].owner == before.objs[k][i].owner && g.objs[k][i].id == before.objs[k][i].id &&
			      g.objs[k][i].vars == before.objs[k][i].vars);
	}
	// an unknown value is off as well
	FreshFolder("bad");
	ResetForTest();
	g_cfgValue = 7;
	g_logLines = 0;
	FakeSource h = MakeGame(false);
	TurnWith(h, 3);
	CHECK(h.calls == 0);
	CHECK(!Exists(kDigestFile) && !Exists(kDumpFile) && !Exists(kCostFile));
}

// Mode 1: the turn lines, one per kind and turn, no dump; one block per turn even when called again for that turn.
static void TestModeLines()
{
	FreshFolder("lines");
	ResetForTest();
	g_cfgValue = 1;
	g_logLines = 0;
	FakeSource g = MakeGame(false);
	TurnWith(g, 20);
	TurnWith(g, 20);   // the same turn again: nothing more
	TurnWith(g, 21);
	CHECK(g.calls == 2 * kKindCount);
	CHECK(Exists(kDigestFile));
	CHECK(!Exists(kDumpFile));
	CHECK(Exists(kCostFile));
	const std::string s = ReadFile(kDigestFile);
	CHECK(CountLines(s, "#") == 1);
	CHECK(CountLines(s, "turn\tkind\tcount\thash") == 1);
	CHECK(CountLines(s, "20\t") == kKindCount);
	CHECK(CountLines(s, "21\t") == kKindCount);
	CHECK(CountLines(s, "20\tplayers\t3\t") == 1);
	CHECK(CountLines(s, "20\tcities\t3\t") == 1);
	CHECK(CountLines(s, "20\tunits\t2\t") == 1);
	CHECK(CountLines(s, "20\tplots\t6\t") == 1);
	CHECK(CountLines(s, "20\trandom\t1\t") == 1);
	// the line is the pure function's
	FakeSource ref = MakeGame(false);
	CHECK(s.find(Line(20, DigestKind(kCities, ref.objs[kCities]))) != std::string::npos);
	const std::string c = ReadFile(kCostFile);
	CHECK(CountLines(c, "turn\tms\tobjects\tvars\tbytes") == 1);
	CHECK(CountLines(c, "20\t") == 1 && CountLines(c, "21\t") == 1);
	CHECK(g_logLines == 1);  // one "on" line, at the first turn
}

// Mode 2: the lines and the per-object dump.
static void TestModeDump()
{
	FreshFolder("dump");
	ResetForTest();
	g_cfgValue = 2;
	FakeSource g = MakeGame(true);
	TurnWith(g, 7);
	CHECK(Exists(kDigestFile));
	CHECK(Exists(kDumpFile));
	const std::string d = ReadFile(kDumpFile);
	CHECK(CountLines(d, "turn\tkind\tobject\tvar\tvalue") == 1);
	// in the fixed order whatever the collection order: city 0.8192 before 0.8193 before 1.8192
	const size_t a = d.find("7\tcities\t0.8192\tn\t2\n"), b = d.find("7\tcities\t0.8193\tn\t2\n"),
	             c = d.find("7\tcities\t1.8192\tn\t2\n");
	CHECK(a != std::string::npos && b != std::string::npos && c != std::string::npos);
	CHECK(a < b && b < c);
	CHECK(d.find("7\tcities\t0.8193\t0\t616263\n") != std::string::npos);
	CHECK(d.find("7\trandom\t0\t0\tefcdab8967452301\n") != std::string::npos);
	CHECK(CountLines(d, "7\tplots\t") == 12);  // 6 plots: a count row and one variable each
}

// Two runs over equal games give equal files (digest and dump), whatever the collection order.
static void TestRepeatable()
{
	std::string files[2][2];
	for (int run = 0; run < 2; ++run)
	{
		FreshFolder(run ? "repeat-b" : "repeat-a");
		ResetForTest();
		g_cfgValue = 2;
		FakeSource g = MakeGame(run == 1);
		for (int t = 30; t < 33; ++t)
			TurnWith(g, t);
		files[run][0] = ReadFile(kDigestFile);
		files[run][1] = ReadFile(kDumpFile);
	}
	CHECK(!files[0][0].empty() && files[0][0] == files[1][0]);
	CHECK(!files[0][1].empty() && files[0][1] == files[1][1]);
}

// A source that fails one kind: that kind's line says so, the others are written.
class FailingSource : public FakeSource
{
public:
	virtual bool Collect(int kind, std::vector<Object>& out)
	{
		++calls;
		if (kind == kUnits)
			return false;
		out = objs[kind];
		return true;
	}
};

static void TestCollectFailure()
{
	FreshFolder("fail");
	ResetForTest();
	g_cfgValue = 1;
	FailingSource g;
	FakeSource full = MakeGame(false);
	for (int k = 0; k < kKindCount; ++k)
		g.objs[k] = full.objs[k];
	TurnWith(g, 4);
	const std::string s = ReadFile(kDigestFile);
	CHECK(CountLines(s, "4\tunits\t-1\tfailed") == 1);
	CHECK(CountLines(s, "4\tcities\t3\t") == 1);
}

int main()
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	char root[MAX_PATH];
	sprintf_s(root, "%smp-digest-test-%lu", tmp, GetCurrentProcessId());
	CreateDirectoryA(root, NULL);
	g_root = root;
	printf("test_mp_digest: working folders under %s\n", root);

	TestFnv();
	TestKindNames();
	TestOrderIndependence();
	TestSensitivity();
	TestNoPointers();
	TestLineFormat();
	TestDumpFormat();
	TestModeValues();
	TestKeyOff();
	TestModeLines();
	TestModeDump();
	TestRepeatable();
	TestCollectFailure();
	ResetForTest();  // closes the files

	printf("test_mp_digest: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
