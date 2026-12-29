// minimap_inputs_test.cpp - the minimap's scene-bundle member (epic 0377, ticket 5202; research/05-graphics-composition/
// minimap-server.md section 3.4). Written 2026-12-01 for this repository (GPL-3.0-or-later).
//
// c5r::minimap's inputs have their own file form, 'C5MM' version 1 (render/include/c5r/minimap/minimap.h): the member a
// bundle will hold for the server's minimap once ticket 5203 makes server.exe draw it (the recorder writing it, the
// player replaying it and the format_version raise are 5203's, rule A). This program tests the form (positives and a
// negative per check) and fills the inputs from a library bundle's feed as the server will (the plot table of the feed's
// PLOTS records and the players of its PLAYERS records), writes them as C5MM, reads them back and draws them with the
// pass and the install's Minimap textures, FR2 counters included.
//
//   minimap_inputs_test.exe --work DIR     (writes only below DIR); last line RESULT: <n> passed, <f> failed, 0 skipped
//
// Needs: the scene library's newest bundle of the scene HUGE_0350 (C5_SCENE_LIBRARY, else the C: copy
// C:/c5-64bit-work/scene-library/bundles; its feed.bin, ice and water members are read) and an install for the textures
// (C5_GAME_DIR, else C5R_GAME_DIR). Either missing is a failure that names it (a skip counts as failed in this suite).
// Ticket 5503 (2026-12-11): the bundle is found by its scene id through the library's index (index.json beside
// bundles/, written by server/tools/scenerun/scenerun.py index), never by a dated folder name: a re-record (5492)
// moves the old bundle to the library's retired/ folder and out of the index. No listed bundle of the scene, or a
// listed one whose folder is missing, fails loudly.
#include "srv_scene_bundle.h"
#include "srv_scene_sources.h"   // ticket 5203: LoadMinimapMember (the player's loader)
#include "srv_minimap.h"         // ticket 5203: the server's fill and colour byte
#include "srv_water_tap.h"       // ticket 5207: the water tap's records (the River mesh)
#include "c5r/ice/ice.h"         // ticket 5207: the ice tap's mesh
#include "shell_shared.h"        // 5204's follow-up: VPShellCamera's grid constants

#include <windows.h>
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "c5r/gamefs/gamefiles.h"
#include "c5r/minimap/minimap.h"
#include "feed/srv_feed.h"

using namespace srvrender::scenebundle;
namespace mm = c5r::minimap;

static int g_pass = 0, g_fail = 0;
static std::wstring g_work;

#define CHECK(cond, ...)                                                                                                  \
	do                                                                                                                    \
	{                                                                                                                     \
		if(cond)                                                                                                          \
			++g_pass;                                                                                                     \
		else                                                                                                              \
		{                                                                                                                 \
			++g_fail;                                                                                                     \
			printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);                                                        \
			printf(__VA_ARGS__);                                                                                          \
			printf("\n");                                                                                                 \
			fflush(stdout);                                                                                               \
		}                                                                                                                 \
	} while(0)

static const char* kHugeScene = "HUGE_0350";   // ticket 5503: the scene id, not a dated bundle folder

static std::string Env(const char* a, const char* b, const char* dflt)
{
	const char* v = getenv(a);
	if((!v || !*v) && b)
		v = getenv(b);
	return (v && *v) ? std::string(v) : std::string(dflt ? dflt : "");
}

static bool ReadAll(const std::string& path, std::vector<uint8_t>* out)
{
	FILE* f = fopen(path.c_str(), "rb");
	if(!f)
		return false;
	out->clear();
	uint8_t b[65536];
	size_t n;
	while((n = fread(b, 1, sizeof b, f)) > 0)
		out->insert(out->end(), b, b + n);
	fclose(f);
	return true;
}

// Ticket 5503: the library index's bundle entries. A small reader of the JSON scenerun.py writes: the top object's
// "bundles" object, per key its "save" string; every other value is skipped (but must be well-formed JSON).
struct IndexEntry
{
	std::string name, save;
};

class IndexReader
{
public:
	explicit IndexReader(const std::string& s) : m_s(s) {}
	bool read(std::vector<IndexEntry>* out, std::string* why)
	{
		ws();
		if(!eat('{'))
			return bad("the top value is not an object", why);
		bool any = false;
		ws();
		if(eat('}'))
			return bad("no \"bundles\" object", why);
		for(;;)
		{
			std::string key;
			ws();
			if(!str(&key) || (ws(), !eat(':')))
				return bad("a malformed top-level key", why);
			ws();
			if(key == "bundles")
			{
				if(!bundles(out))
					return bad("a malformed \"bundles\" object", why);
				any = true;
			}
			else if(!skip(0))
				return bad("a malformed value of \"" + key + "\"", why);
			ws();
			if(eat(','))
				continue;
			if(eat('}'))
				break;
			return bad("a malformed top object", why);
		}
		ws();
		if(m_i != m_s.size())
			return bad("text after the top object", why);
		return any ? true : bad("no \"bundles\" object", why);
	}

private:
	bool bad(const std::string& what, std::string* why)
	{
		*why = what + " (at byte " + std::to_string(m_i) + ")";
		return false;
	}
	void ws()
	{
		while(m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\n' || m_s[m_i] == '\r'))
			++m_i;
	}
	bool eat(char c)
	{
		if(m_i < m_s.size() && m_s[m_i] == c)
		{
			++m_i;
			return true;
		}
		return false;
	}
	bool str(std::string* out)   // bundle names and saves are ASCII: an escape other than \" \\ \/ is refused
	{
		if(!eat('"'))
			return false;
		out->clear();
		while(m_i < m_s.size())
		{
			char c = m_s[m_i++];
			if(c == '"')
				return true;
			if((unsigned char)c < 0x20)
				return false;
			if(c == '\\')
			{
				if(m_i >= m_s.size())
					return false;
				c = m_s[m_i++];
				if(c != '"' && c != '\\' && c != '/')
					return false;
			}
			out->push_back(c);
		}
		return false;
	}
	bool skip(int depth)   // any JSON value
	{
		if(depth > 32 || m_i >= m_s.size())
			return false;
		std::string s;
		const char c = m_s[m_i];
		if(c == '"')
			return str(&s);
		if(c == '{' || c == '[')
		{
			const char close = c == '{' ? '}' : ']';
			++m_i;
			ws();
			if(eat(close))
				return true;
			for(;;)
			{
				ws();
				if(c == '{' && (!str(&s) || (ws(), !eat(':'))))
					return false;
				ws();
				if(!skip(depth + 1))
					return false;
				ws();
				if(eat(','))
					continue;
				return eat(close);
			}
		}
		const size_t start = m_i;
		while(m_i < m_s.size() && (isalnum((unsigned char)m_s[m_i]) || m_s[m_i] == '-' || m_s[m_i] == '+' || m_s[m_i] == '.'))
			++m_i;
		const std::string w = m_s.substr(start, m_i - start);
		if(w == "true" || w == "false" || w == "null")
			return true;
		char* end = nullptr;
		strtod(w.c_str(), &end);
		return !w.empty() && end && *end == 0;
	}
	bool bundles(std::vector<IndexEntry>* out)
	{
		if(!eat('{'))
			return false;
		ws();
		if(eat('}'))
			return true;
		for(;;)
		{
			IndexEntry e;
			ws();
			if(!str(&e.name) || (ws(), !eat(':')) || (ws(), !eat('{')))
				return false;
			ws();
			if(!eat('}'))
				for(;;)
				{
					std::string k;
					ws();
					if(!str(&k) || (ws(), !eat(':')))
						return false;
					ws();
					if(k == "save" && m_i < m_s.size() && m_s[m_i] == '"')
					{
						if(!str(&e.save))
							return false;
					}
					else if(!skip(1))
						return false;
					ws();
					if(eat(','))
						continue;
					if(eat('}'))
						break;
					return false;
				}
			out->push_back(e);
			ws();
			if(eat(','))
				continue;
			return eat('}');
		}
	}
	const std::string& m_s;
	size_t m_i = 0;
};

// The newest bundle of a scene id that the library's index lists. LIB is the bundles/ folder (C5_SCENE_LIBRARY); the
// index is LIB/../index.json. An entry is of the scene when its "save" is "<prefix>-<scene>" (C5H-0301-HUGE_0350) and its
// name is "<save>_<yyyymmdd-hhmmss>_<machine>" (the recorder's folder name); the newest is the largest stamp. Retired
// bundles are not in the index (5492 moved the old HUGE_0350 to retired/). False, with WHY naming the index and the
// scene, when the index is missing or malformed, lists no bundle of the scene, or lists one whose folder is missing.
static bool FindBundleByScene(const std::string& lib, const std::string& scene, std::string* dir, std::string* why)
{
	std::string root = lib;
	while(!root.empty() && (root.back() == '/' || root.back() == '\\'))
		root.pop_back();
	const std::string index = root + "/../index.json";
	std::vector<uint8_t> raw;
	if(!ReadAll(index, &raw))
	{
		*why = "no library index " + index + " (C5_SCENE_LIBRARY names the bundles/ folder; scenerun.py index writes it)";
		return false;
	}
	const std::string text(raw.begin(), raw.end());
	std::vector<IndexEntry> entries;
	std::string err;
	IndexReader rd(text);
	if(!rd.read(&entries, &err))
	{
		*why = "the library index " + index + " is not readable: " + err;
		return false;
	}
	const std::string tail = "-" + scene;
	std::string best, bestStamp;
	int found = 0;
	for(const IndexEntry& e : entries)
	{
		if(e.save.size() <= tail.size() || e.save.compare(e.save.size() - tail.size(), tail.size(), tail) != 0)
			continue;
		// <save>_<yyyymmdd-hhmmss>_<machine>
		const std::string head = e.save + "_";
		if(e.name.compare(0, head.size(), head) != 0 || e.name.size() < head.size() + 16 || e.name[head.size() + 15] != '_')
		{
			*why = "the library index " + index + " lists \"" + e.name + "\" of the save " + e.save +
			       " with a name not of the form <save>_<yyyymmdd-hhmmss>_<machine>";
			return false;
		}
		const std::string stamp = e.name.substr(head.size(), 15);
		bool digits = stamp[8] == '-';
		for(size_t i = 0; i < stamp.size(); ++i)
			digits = digits && (i == 8 || isdigit((unsigned char)stamp[i]));
		if(!digits)
		{
			*why = "the library index " + index + " lists \"" + e.name + "\" with the stamp \"" + stamp +
			       "\", not yyyymmdd-hhmmss";
			return false;
		}
		++found;
		if(stamp > bestStamp)
		{
			bestStamp = stamp;
			best = e.name;
		}
	}
	if(!found)
	{
		*why = "the library index " + index + " lists no bundle of the scene " + scene + " (" +
		       std::to_string(entries.size()) + " bundle(s) listed)";
		return false;
	}
	*dir = root + "/" + best;
	const DWORD at = GetFileAttributesA(dir->c_str());
	if(at == INVALID_FILE_ATTRIBUTES || !(at & FILE_ATTRIBUTE_DIRECTORY))
	{
		*why = "the library index " + index + " lists " + best + " (the newest of " + std::to_string(found) +
		       " of the scene " + scene + ") but its folder is missing: " + *dir;
		return false;
	}
	printf("bundle by scene: %s -> %s (newest of %d listed in %s)\n", scene.c_str(), best.c_str(), found, index.c_str());
	return true;
}

// The huge bundle's folder, looked up once (a failure is one loud CHECK per caller).
static bool HugeBundleDir(std::string* dir)
{
	static bool done = false, ok = false;
	static std::string s_dir, s_why;
	if(!done)
	{
		done = true;
		ok = FindBundleByScene(Env("C5_SCENE_LIBRARY", nullptr, "C:/c5-64bit-work/scene-library/bundles"), kHugeScene,
		                       &s_dir, &s_why);
	}
	CHECK(ok, "the scene library's %s bundle is needed: %s", kHugeScene, s_why.c_str());
	*dir = s_dir;
	return ok;
}

// Ticket 5503: the lookup on synthetic libraries below the work folder: the newest of the scene among others, retired
// and unlisted folders not taken, and a refusal per check (no index, malformed, no entry, a missing folder, a bad name).
static void WriteText(const std::string& path, const std::string& text)
{
	FILE* f = fopen(path.c_str(), "wb");
	if(f)
	{
		fwrite(text.data(), 1, text.size(), f);
		fclose(f);
	}
}

static void TestBundleLookup()
{
	const std::string w = std::string(c5r::gamefs::toUtf8(g_work)) + "/lookup";
	CreateDirectoryA(w.c_str(), nullptr);
	auto lib = [&](const char* name, const std::vector<std::string>& folders, const char* index) {
		const std::string root = w + "/" + name;
		CreateDirectoryA(root.c_str(), nullptr);
		CreateDirectoryA((root + "/bundles").c_str(), nullptr);
		CreateDirectoryA((root + "/retired").c_str(), nullptr);
		for(const std::string& f : folders)
			CreateDirectoryA((root + "/" + f).c_str(), nullptr);
		if(index)
			WriteText(root + "/index.json", index);
		return root + "/bundles";
	};
	auto entry = [](const char* name, const char* save) {
		return std::string("  \"") + name + "\": {\"bytes\": 1, \"created\": \"2026-12-11T12:28:08-05:00\", \"map\": \"128x84\", "
		       "\"members\": [1, {\"a\": null}], \"save\": \"" + save + "\", \"turn\": 350}";
	};
	const std::string a = "C5H-0301-HUGE_0350_20261122-124422_workstation", b = "C5H-0301-HUGE_0350_20261211-122643_workstation",
	                  r = "C5H-0301-HUGE_0350_20261212-000000_workstation", t = "C5H-0301-TINY_0009_20261219-123934_workstation";
	const std::string good = "{\n \"bundles\": {\n" + entry(a.c_str(), "C5H-0301-HUGE_0350") + ",\n" +
	                         entry(b.c_str(), "C5H-0301-HUGE_0350") + ",\n" + entry(t.c_str(), "C5H-0301-TINY_0009") +
	                         "\n },\n \"by\": \"server/tools/scenerun/scenerun.py index\",\n \"format_version\": 1\n}\n";
	std::string dir, why;
	// the newest listed; a newer folder in retired/ and an unlisted newer folder in bundles/ are not taken
	std::string l = lib("ok", {"bundles/" + a, "bundles/" + b, "bundles/" + t, "retired/" + r, "bundles/" + r}, good.c_str());
	CHECK(FindBundleByScene(l, "HUGE_0350", &dir, &why) && dir == l + "/" + b, "newest: %s (%s)", dir.c_str(), why.c_str());
	CHECK(FindBundleByScene(l + "/", "TINY_0009", &dir, &why) && dir == l + "/" + t, "other scene: %s (%s)", dir.c_str(), why.c_str());
	// a scene id that is only a suffix of another's ("0350" of "HUGE_0350") is not that scene's
	CHECK(!FindBundleByScene(l, "0350", &dir, &why) && why.find("lists no bundle of the scene 0350") != std::string::npos,
	      "a partial scene id was taken: %s", why.c_str());
	// refusals
	l = lib("noindex", {"bundles/" + b}, nullptr);
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("no library index") == 0, "no index: %s", why.c_str());
	l = lib("noscene", {"bundles/" + t}, ("{\"bundles\": {" + entry(t.c_str(), "C5H-0301-TINY_0009") + "}}").c_str());
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("lists no bundle of the scene HUGE_0350") != std::string::npos,
	      "no entry: %s", why.c_str());
	l = lib("empty", {}, "{\"bundles\": {}}");
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("(0 bundle(s) listed)") != std::string::npos,
	      "empty index: %s", why.c_str());
	l = lib("nofolder", {"bundles/" + a, "retired/" + b}, good.c_str());   // the newest listed was moved to retired/
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("its folder is missing") != std::string::npos &&
	      why.find(b) != std::string::npos, "a missing folder: %s", why.c_str());
	const char* malformed[] = {"", "[]", "{\"bundles\": [1]}", "{\"bundles\": {\"x\": {\"save\": \"a\"}}", "{\"by\": 1}",
	                           "{\"bundles\": {}} x", "{\"bundles\": {\"x\": {\"save\": \"a\\u0041\"}}}", "{\"bundles\": {}, \"n\": 1e}"};
	int n = 0;
	for(const char* m : malformed)
	{
		l = lib(("bad" + std::to_string(n++)).c_str(), {}, m);
		CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("is not readable") != std::string::npos,
		      "malformed index %d (%s) taken: %s", n - 1, m, why.c_str());
	}
	l = lib("badname", {}, ("{\"bundles\": {" + entry("C5H-0301-HUGE_0350-20261211", "C5H-0301-HUGE_0350") + "}}").c_str());
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("not of the form") != std::string::npos, "a bad name: %s",
	      why.c_str());
	l = lib("badstamp", {}, ("{\"bundles\": {" + entry("C5H-0301-HUGE_0350_2026121x-122643_workstation", "C5H-0301-HUGE_0350") +
	                         "}}").c_str());
	CHECK(!FindBundleByScene(l, "HUGE_0350", &dir, &why) && why.find("not yyyymmdd-hhmmss") != std::string::npos, "a bad stamp: %s",
	      why.c_str());
	printf("bundle lookup: done\n");
}

// The feed's plot record to the minimap's (minimap-server.md 2.1: the terrain class from TERRAIN_COAST 5 and
// TERRAIN_OCEAN 6, the mountain list from plot type 0, fog bit 0 revealed; the owner only on land cells, 2.3; the river
// edges only when the record carries them, ticket 0631). The server's integration (5203) fills its inputs the same way.
static void FillPlots(const std::vector<SrvFeed::PlotRecord>& t, int w, int h, mm::Inputs* in)
{
	in->map.width = w;
	in->map.height = h;
	in->plots.assign((size_t)w * h, mm::Plot());
	for(size_t i = 0; i < in->plots.size(); ++i)
	{
		const SrvFeed::PlotRecord& r = t[i];
		mm::Plot& p = in->plots[i];
		p.terrainClass = r.terrain == 5 ? mm::kCoast : (r.terrain == 6 ? mm::kOcean : mm::kLand);
		p.flags = (uint8_t)((r.plotType == 0 ? mm::kMountain : 0) | ((r.fow & 1) ? mm::kExplored : 0));
		p.owner = (p.terrainClass == mm::kLand && r.owner >= 0 && r.owner < mm::kMaxPlayers) ? r.owner : (int8_t)-1;
		p.riverEdges = (r.known & SrvFeed::kPlotKnownRiverEdges) ? (uint8_t)(r.riverEdges & 7) : 0;
	}
}

static void TestFileForm()
{
	mm::Inputs in;
	in.map.width = 12;
	in.map.height = 9;
	in.map.setDefaults();
	in.plots.assign(12 * 9, mm::Plot());
	in.plots[30].terrainClass = mm::kLand;
	in.plots[30].owner = 5;
	in.plots[30].flags = mm::kExplored | mm::kMountain;
	in.box = mm::Box{2, 1, 9, 7};
	in.cities.push_back(mm::City{30, 5});
	mm::Dot d;
	d.plot = 31;
	in.dots.push_back(d);
	in.frame.views = 2;
	in.iceTriangles = {mm::Vec2{0, 0}, mm::Vec2{1, 0}, mm::Vec2{0, 1}};
	std::vector<uint8_t> b = mm::encodeInputs(in);
	mm::Inputs out;
	c5r::Status s = mm::decodeInputs(b.data(), b.size(), out);
	CHECK(s.ok(), "decode: %s", s.str().c_str());
	CHECK(mm::encodeInputs(out) == b, "round trip changed bytes");
	std::string path = std::string(c5r::gamefs::toUtf8(g_work)) + "/form.c5mm";
	s = mm::writeInputs(path, in);
	CHECK(s.ok(), "write: %s", s.str().c_str());
	s = mm::readInputs(path, out);
	CHECK(s.ok() && mm::encodeInputs(out) == b, "read back: %s", s.str().c_str());
	// a negative per check
	struct Neg { const char* what; size_t at; uint8_t value; c5r::Err want; };
	const Neg negs[] = {
		{"magic", 0, 'X', c5r::Err::BadMagic},
		{"version", 4, 9, c5r::Err::BadVersion},
		{"header bytes", 8, 17, c5r::Err::BadLayout},
		{"reserved", 12, 1, c5r::Err::BadLayout},
		{"wrap flag", 16 + 16 + 8, 2, c5r::Err::BadLayout},
		{"view count", 16 + 16 + 28 + 16 + 12, 5, c5r::Err::BadLayout},
		{"plot class", 608 + 4 * 30, 4, c5r::Err::BadLayout},
		{"city owner", 608 + 4 * 108 + 4, 64, c5r::Err::BadLayout},
	};
	for(const Neg& n : negs)
	{
		std::vector<uint8_t> x = b;
		x[n.at] = n.value;
		s = mm::decodeInputs(x.data(), x.size(), out);
		CHECK(s.code == n.want, "%s: want %s, got %s", n.what, c5r::errName(n.want), s.str().c_str());
	}
	s = mm::decodeInputs(b.data(), b.size() - 3, out);
	CHECK(s.code == c5r::Err::Truncated, "short file: %s", s.str().c_str());
	std::vector<uint8_t> x = b;
	x.push_back(0);
	s = mm::decodeInputs(x.data(), x.size(), out);
	CHECK(s.code == c5r::Err::BadLayout, "trailing byte: %s", s.str().c_str());
	s = mm::readInputs(path + ".missing", out);
	CHECK(s.code == c5r::Err::Io, "missing file: %s", s.str().c_str());
}

static void TestHugeBundle()
{
	std::string hugeDir;
	if(!HugeBundleDir(&hugeDir))
		return;
	std::string feedPath = hugeDir + "/feed.bin";
	std::vector<uint8_t> raw;
	if(!ReadAll(feedPath, &raw))
	{
		CHECK(false, "the library bundle's feed is needed: %s (C5_SCENE_LIBRARY)", feedPath.c_str());
		return;
	}
	std::vector<FeedRecord> recs;
	CheckResult res;
	c5r::Status s = ParseFeed(raw, &recs, &res);
	CHECK(s.ok(), "ParseFeed: %s", res.line().c_str());
	const FeedRecord* plots = nullptr;
	std::vector<SrvFeed::PlayerRecord> players;
	bool seen[mm::kMaxPlayers] = {};
	for(const FeedRecord& r : recs)
	{
		if(r.type == kFeedPlots && !plots && r.width > 0)
			plots = &r;
		if(r.type == kFeedDrain)
		{
			std::vector<const std::vector<SrvFeed::PlayerRecord>*> lists;
			lists.push_back(&r.batch.players);
			for(const auto& c : r.playerCopies)
				lists.push_back(&c);
			for(const auto* l : lists)
				for(const SrvFeed::PlayerRecord& p : *l)
					if(p.player >= 0 && p.player < mm::kMaxPlayers && !seen[p.player])
					{
						seen[p.player] = true;
						players.push_back(p);
					}
		}
	}
	CHECK(plots && plots->width == 128 && plots->height == 80, "no 128 x 80 plot table in %s", feedPath.c_str());
	if(!plots)
		return;
	mm::Inputs in;
	FillPlots(plots->plots, 128, 80, &in);
	in.map.wrapX = true;
	in.map.setDefaults();
	in.box = mm::Box{-1, 0, 126, 79};   // minimap-server.md 2.11: the huge save's whole-map box
	// Colours: the feed carries each player's PlayerColors row id (PlayerRecord::colour); the bytes come from the
	// database (epic brief 4.5, 5203). This test uses a palette of its own per row id, with 2.1's swap for city-states.
	for(const SrvFeed::PlayerRecord& p : players)
	{
		uint8_t c0[4] = {(uint8_t)(p.colour * 37), (uint8_t)(p.colour * 91), (uint8_t)(p.colour * 53), 255};
		uint8_t c1[4] = {(uint8_t)(255 - c0[0]), (uint8_t)(255 - c0[1]), (uint8_t)(255 - c0[2]), 255};
		bool minor = (p.flags & 1) != 0;
		memcpy(in.colours[p.player].a, minor ? c1 : c0, 4);
		memcpy(in.colours[p.player].b, minor ? c0 : c1, 4);
	}
	size_t land = 0, mountains = 0, explored = 0, owned = 0;
	for(const mm::Plot& p : in.plots)
	{
		land += p.terrainClass == mm::kLand;
		mountains += (p.flags & mm::kMountain) != 0;
		explored += (p.flags & mm::kExplored) != 0;
		owned += p.owner >= 0;
	}
	printf("huge bundle: %zu plots, land %zu, mountains %zu, explored %zu, owned land %zu, players %zu\n", in.plots.size(),
	       land, mountains, explored, owned, players.size());
	// the counts of the recorded table (5202's scratch read of the same feed, equal to 3608's plots.json)
	CHECK(land == 2689 && mountains == 66 && explored == 9808, "plot counts land %zu mountains %zu explored %zu", land,
	      mountains, explored);
	CHECK(players.size() >= 33, "players %zu", players.size());
	// the member's round trip
	std::string path = std::string(c5r::gamefs::toUtf8(g_work)) + "/huge.c5mm";
	s = mm::writeInputs(path, in);
	CHECK(s.ok(), "write: %s", s.str().c_str());
	mm::Inputs back;
	s = mm::readInputs(path, back);
	CHECK(s.ok() && mm::encodeInputs(back) == mm::encodeInputs(in), "read back: %s", s.str().c_str());
	// draw it with the install's textures
	std::string game = Env("C5_GAME_DIR", "C5R_GAME_DIR", nullptr);
	c5r::gamefs::GameFiles fs;
	s = game.empty() ? c5r::Status::fail(c5r::Err::NotFound, "C5_GAME_DIR / C5R_GAME_DIR not set")
	                 : fs.open(c5r::gamefs::fromUtf8(game));
	CHECK(s.ok(), "the install is needed for the Minimap textures: %s", s.str().c_str());
	if(!s.ok())
		return;
	mm::Textures tex;
	s = tex.load(fs);
	CHECK(s.ok(), "textures: %s", s.str().c_str());
	if(!s.ok())
		return;
	mm::Minimap m;
	s = m.init(tex);
	CHECK(s.ok(), "init: %s", s.str().c_str());
	bool changed = false;
	s = m.update(back, &changed);
	CHECK(s.ok() && changed && m.width() == 320 && m.height() == 190, "first draw: %s", s.str().c_str());
	std::vector<uint8_t> first = m.rgba();
	size_t black = 0;
	for(size_t i = 0; i < first.size(); i += 4)
		black += first[i] == 0 && first[i + 1] == 0 && first[i + 2] == 0;
	CHECK(black < first.size() / 4 / 2, "the picture is mostly black (%zu texels)", black);
	// FR2: unchanged, a camera move (frame only), a fog change (full)
	s = m.update(back, &changed);
	CHECK(s.ok() && !changed, "same inputs redrew");
	back.frame.views = 1;
	mm::Vec2 a = mm::plotCentre(back.map, 60, 40), c = mm::plotCentre(back.map, 70, 46);
	back.frame.corners[0][0] = a;
	back.frame.corners[0][1] = mm::Vec2{a.x - 60, c.y};
	back.frame.corners[0][2] = mm::Vec2{c.x, a.y};
	back.frame.corners[0][3] = mm::Vec2{c.x + 60, c.y};
	s = m.update(back, &changed);
	CHECK(s.ok() && changed && m.counters().frameOnlyRedraws == 1 && m.counters().fullRedraws == 1, "camera move: %s",
	      m.statsLine().c_str());
	back.plots[40 * 128 + 64].flags ^= mm::kExplored;
	s = m.update(back, &changed);
	CHECK(s.ok() && changed && m.counters().partialRedraws == 1 && m.counters().fullRedraws == 1, "fog change: %s",
	      m.statsLine().c_str());
	mm::Minimap fresh;
	s = fresh.init(tex);
	if(s.ok())
		s = fresh.update(back);
	CHECK(s.ok() && fresh.rgba() == m.rgba(), "the partial picture differs from a fresh full draw");
	back.plots[40 * 128 + 64].owner = (int8_t)(back.plots[40 * 128 + 64].owner == 3 ? 4 : 3);
	back.plots[40 * 128 + 64].terrainClass = mm::kLand;
	s = m.update(back, &changed);
	CHECK(s.ok() && changed && m.counters().fullRedraws == 2, "owner change: %s", m.statsLine().c_str());
	printf("%s\n", m.statsLine().c_str());
}

// Ticket 5203 (rule A, format version 12): the server's fill (srv_minimap.cpp) equals this test's FillPlots on the huge
// bundle's table; the colour byte rule; the member kind minimap_inputs: its name, path rule and version line; the
// recorder's member written with the bundle writer and read back by the player's loader (srv_scene_sources.h
// LoadMinimapMember), byte-equal; render_minimap off, on with the gap note, on with neither.
static void TestServerMember()
{
	CHECK(srvrender::MinimapColourByte(0.0509803921568627) == 13 && srvrender::MinimapColourByte(1.0) == 255 &&
	      srvrender::MinimapColourByte(-0.5) == 0 && srvrender::MinimapColourByte(0.5) == 127,
	      "colour bytes %u %u", (unsigned)srvrender::MinimapColourByte(0.0509803921568627), (unsigned)srvrender::MinimapColourByte(0.5));
	CHECK(kFormatVersion == 12 && kMinimapFormatVersion == 12 && FormatVersionChange(12)[0] != 0,
	      "format version %u", (unsigned)kFormatVersion);
	CHECK(strcmp(MemberKindName(MemberKind::MinimapInputs), "minimap_inputs") == 0, "kind name %s",
	      MemberKindName(MemberKind::MinimapInputs));
	MemberKind k = MemberKind::Heightfield;
	CHECK(MemberKindFromName("minimap_inputs", &k) && k == MemberKind::MinimapInputs, "kind from name");
	// a small inputs set
	mm::Inputs in;
	in.map.width = 12;
	in.map.height = 9;
	in.map.setDefaults();
	std::vector<SrvFeed::PlotRecord> t(12 * 9);
	for(size_t i = 0; i < t.size(); ++i)
	{
		t[i] = SrvFeed::PlotRecord();
		t[i].terrain = (int8_t)(i % 7);
		t[i].plotType = (int8_t)(i % 4);
		t[i].owner = (int8_t)((i % 5) - 1);
		t[i].fow = (uint8_t)(i % 3);
		t[i].riverEdges = (uint8_t)(i % 8);
		t[i].known = (uint8_t)((i % 2) ? SrvFeed::kPlotKnownRiverEdges : 0);
	}
	mm::Inputs a, b;
	FillPlots(t, 12, 9, &a);
	srvrender::MinimapFillPlots(t, 12, 9, &b);
	a.map.setDefaults();
	b.map.setDefaults();
	CHECK(mm::encodeInputs(a) == mm::encodeInputs(b), "the server's fill differs from the test's");
	b.box = mm::Box{1, 1, 8, 6};
	b.cities.push_back(mm::City{30, 2});
	const std::vector<uint8_t> bytes = mm::encodeInputs(b);
	// the member through the bundle writer and the player's loader
	auto bundle = [&](const wchar_t* name, bool member, const char* renderMinimap, const char* note, Manifest* m) -> bool {
		std::wstring dir = g_work + L"/" + name;
		Writer w;
		c5r::Status s = w.open(dir);
		if(!s.ok())
			return false;
		if(member)
		{
			s = w.addMember("minimap.c5mm", MemberKind::MinimapInputs, bytes.data(), bytes.size());
			if(!s.ok())
				return false;
		}
		if(renderMinimap)
			m->renderConfig["render_minimap"] = renderMinimap;
		if(note)
			m->versionNotes.push_back(note);
		return w.finish(*m).ok();
	};
	{
		Writer w;
		CHECK(w.open(g_work + L"/b5203_badpath").ok() &&
		      !w.addMember("minimap.bin", MemberKind::MinimapInputs, bytes.data(), bytes.size()).ok(), "a wrong member path was taken");
	}
	Manifest m1;
	CHECK(bundle(L"b5203_on", true, "1", nullptr, &m1), "the bundle with the member was not written");
	mm::Inputs back;
	bool present = false;
	std::string note, why;
	CHECK(srvrender::LoadMinimapMember(g_work + L"/b5203_on", m1, &back, &present, &note, &why) && present &&
	      mm::encodeInputs(back) == bytes, "the member read back: %s", why.c_str());
	Manifest m2;
	CHECK(bundle(L"b5203_off", false, nullptr, nullptr, &m2), "the bundle without the key");
	present = true;
	CHECK(srvrender::LoadMinimapMember(g_work + L"/b5203_off", m2, &back, &present, &note, &why) && !present,
	      "render_minimap absent: %s", why.c_str());
	Manifest m3;
	CHECK(bundle(L"b5203_note", false, "1", "gap: minimap: no picture in the span", &m3), "the bundle with the note");
	CHECK(srvrender::LoadMinimapMember(g_work + L"/b5203_note", m3, &back, &present, &note, &why) && !present &&
	      note.find("gap: minimap") == 0, "on with the gap note: %s", why.c_str());
	Manifest m4;
	CHECK(bundle(L"b5203_none", false, "1", nullptr, &m4), "the bundle with neither");
	why.clear();
	CHECK(!srvrender::LoadMinimapMember(g_work + L"/b5203_none", m4, &back, &present, &note, &why) &&
	      why.find("minimap.c5mm") != std::string::npos, "on with neither member nor note was taken: %s", why.c_str());
	printf("server member: done\n");
}

// 5204's follow-up (minimap-server.md 4.11): the map's grid from the camera block's grid constants. A camera block as the
// EXE holds it for a W x H map (camera-and-picking.md 5 [L]: samples 64 W x 64 (H + 4), sx 1.0, sy 0.866, ox 32 W,
// oy 32 (H + 4) x 0.866, hex-to-world y translation 128.0033); the plot centres must land on the world's (the height
// field's sample rule, asset-pipeline.md 4.2 point 5 / city-renderer.md 5.2: y = (64 r + 128) 0.866 - 32 (H + 4) 0.866).
// Ticket 5472 (minimap-server.md section 7): 0865's EXE-side whole-map override reaches the server's minimap fill.
// InGame Editor+'s Glance at map (FOW_SetAll(0), fowType 2) makes every plot explored on the EXE's minimap; the server's
// fill takes an override only when its state is explored (fowType 1 or 2): the EXE's minimap handler ignores an
// unexplored whole-map event (observer-switch-minimap.md 6.6), so RestoreFog's FOW_SetAll(1) and a load's reset change no
// plot. A plot released by its own per-plot event follows the DLL's table again; a mask of another size is not taken.
static void TestFogOverride()
{
	const int w = 6, h = 4;
	std::vector<SrvFeed::PlotRecord> t((size_t)w * h);
	for(size_t i = 0; i < t.size(); ++i)
	{
		t[i] = SrvFeed::PlotRecord();
		t[i].terrain = (int8_t)(i % 7);
		t[i].fow = (uint8_t)(i < 3 ? 3 : (i < 5 ? 1 : 0));   // plots 0-2 visible, 3-4 seen, the rest unexplored
	}
	auto explored = [&](const mm::Inputs& in, size_t i) { return (in.plots[i].flags & mm::kExplored) != 0; };
	auto count = [&](const mm::Inputs& in) {
		int n = 0;
		for(size_t i = 0; i < in.plots.size(); ++i)
			n += explored(in, i) ? 1 : 0;
		return n;
	};
	mm::Inputs none, nul;
	srvrender::MinimapFillPlots(t, w, h, &none);
	srvrender::MinimapFillPlots(t, w, h, &nul, nullptr);
	CHECK(count(none) == 5 && mm::encodeInputs(none) == mm::encodeInputs(nul), "no override: %d explored (want 5)", count(none));

	std::vector<uint8_t> mask((size_t)w * h, 1);
	srvrender::MinimapFogOverride o;
	o.plots = mask.data();
	o.width = (uint32_t)w;
	o.height = (uint32_t)h;
	o.explored = true;   // the Glance: fowType 2
	mm::Inputs glance;
	srvrender::MinimapFillPlots(t, w, h, &glance, &o);
	CHECK(count(glance) == w * h, "the Glance: %d of %d explored", count(glance), w * h);
	// only the fog flag changes: terrain, owners, rivers as without the override
	bool same = true;
	for(size_t i = 0; i < t.size(); ++i)
		same = same && glance.plots[i].terrainClass == none.plots[i].terrainClass && glance.plots[i].owner == none.plots[i].owner &&
		       glance.plots[i].riverEdges == none.plots[i].riverEdges &&
		       (glance.plots[i].flags & mm::kMountain) == (none.plots[i].flags & mm::kMountain);
	CHECK(same, "the override changed more than the explored flag");

	mask[10] = 0;   // plot 10 had its own per-plot event (unexplored in the DLL's table): it follows the table again
	mask[11] = 0;
	mm::Inputs released;
	srvrender::MinimapFillPlots(t, w, h, &released, &o);
	CHECK(count(released) == w * h - 2 && !explored(released, 10) && !explored(released, 11) && explored(released, 12),
	      "released plots: %d explored (want %d)", count(released), w * h - 2);

	std::fill(mask.begin(), mask.end(), (uint8_t)1);
	o.explored = false;   // RestoreFog's FOW_SetAll(1) / a load's reset: fowType 0, not taken (the EXE's handler ignores it)
	mm::Inputs cover;
	srvrender::MinimapFillPlots(t, w, h, &cover, &o);
	CHECK(mm::encodeInputs(cover) == mm::encodeInputs(none), "an unexplored override changed the fill (%d explored)", count(cover));

	o.explored = true;   // a mask of another table size (a new map before the fog's re-read): not taken
	o.width = (uint32_t)w + 1;
	std::vector<uint8_t> other((size_t)(w + 1) * h, 1);
	o.plots = other.data();
	mm::Inputs size;
	srvrender::MinimapFillPlots(t, w, h, &size, &o);
	CHECK(mm::encodeInputs(size) == mm::encodeInputs(none), "a mask of another size was taken (%d explored)", count(size));
	o.width = (uint32_t)w;
	o.plots = nullptr;   // no mask (the fog scene off or no table)
	mm::Inputs nomask;
	srvrender::MinimapFillPlots(t, w, h, &nomask, &o);
	CHECK(mm::encodeInputs(nomask) == mm::encodeInputs(none), "a null mask was taken");
}

static void TestGridFromCamera()
{
	auto camFor = [](int w, int h) {
		VPShellCamera c;
		memset(&c, 0, sizeof(c));
		c.gridValid = 1;
		c.sx = 1.0f;
		c.sy = 0.866f;
		c.samplesX = 64u * (uint32_t)w;
		c.samplesY = 64u * (uint32_t)(h + 4);
		c.ox = (float)c.samplesX * c.sx / 2.0f;
		c.oy = (float)c.samplesY * c.sy / 2.0f;
		c.h2w[12] = 32.0007f;
		c.h2w[13] = 128.0033f;
		return c;
	};
	struct Case { int w, h; float oyGrid, oyPlot, gridH; };
	// 66 x 42 (Small Continents, padded panel; W7's live block #25856: cam.oy 1274.75, samplesY 2944), 128 x 80 (huge,
	// unpadded; camera-and-picking.md 5: oy 2327.808), 56 x 36 (Tiny: oy 1108.48). The plot offset = the grid's oy less
	// 128.0033 x 0.866 = 110.851 (H x 27.7128 within 0.07: 1163.94, 2217.02, 997.66).
	const Case cases[] = {{66, 42, 1274.752f, 1163.901f, 2549.504f}, {128, 80, 2327.808f, 2216.957f, 4655.616f}, {56, 36, 1108.48f, 997.629f, 2216.96f}};
	for(const Case& k : cases)
	{
		const VPShellCamera c = camFor(k.w, k.h);
		CHECK(fabsf(c.oy - k.oyGrid) < 0.01f, "%d x %d: the camera block's oy %.3f", k.w, k.h, c.oy);
		mm::MapInfo m;
		srvrender::MinimapFillMap(&c, k.w, k.h, &m);
		CHECK(m.width == k.w && m.height == k.h && m.ox == 32.0f * k.w && fabsf(m.oy - k.oyPlot) < 0.01f &&
		      m.gridWorldW == 64.0f * k.w && fabsf(m.gridWorldH - k.gridH) < 0.01f,
		      "%d x %d: ox %.3f oy %.3f grid %.2f x %.2f", k.w, k.h, m.ox, m.oy, m.gridWorldW, m.gridWorldH);
		// every plot centre on the world's (x exact, y within the matrix's 64.0019 against 64)
		float worst = 0;
		for(int r = 0; r < k.h; r += 1)
			for(int col = 0; col < k.w; col += 7)
			{
				const mm::Vec2 p = mm::plotCentre(m, col, r);
				const float wx = 64.0f * col + 32.0f * (r & 1) + 32.0f - 32.0f * k.w;
				const float wy = (64.0f * r + 128.0f) * 0.866f - 32.0f * (k.h + 4) * 0.866f;
				const float dx = fabsf(p.x - wx), dy = fabsf(p.y - wy);
				if(dx > worst)
					worst = dx;
				if(dy > worst)
					worst = dy;
			}
		CHECK(worst < 0.25f, "%d x %d: a plot centre %.3f world units off the world's", k.w, k.h, worst);
		// 5203's fill (oy = the grid's oy itself) put every plot 2 rows (110.85 units) south of the world: the fault
		mm::MapInfo old = m;
		old.oy = c.oy;
		const float shift = mm::plotCentre(m, 3, 5).y - mm::plotCentre(old, 3, 5).y;
		CHECK(fabsf(shift - 2.0f * 64.0f * 0.866f) < 0.1f, "%d x %d: 5203's shift %.3f", k.w, k.h, shift);
		// the defaults (no camera block) give the same numbers within the matrix's rounding
		mm::MapInfo d;
		srvrender::MinimapFillMap(nullptr, k.w, k.h, &d);
		CHECK(d.ox == m.ox && fabsf(d.oy - m.oy) < 0.1f && fabsf(d.gridWorldH - m.gridWorldH) < 0.2f,
		      "%d x %d: defaults oy %.3f grid h %.2f", k.w, k.h, d.oy, d.gridWorldH);
		// a grid not of this map (samples of another width, not valid): the defaults, never the foreign grid's offsets
		VPShellCamera bad = c;
		bad.samplesX += 64;
		mm::MapInfo e;
		srvrender::MinimapFillMap(&bad, k.w, k.h, &e);
		CHECK(e.ox == d.ox && e.oy == d.oy && e.gridWorldH == d.gridWorldH, "%d x %d: a foreign grid was taken", k.w, k.h);
		bad = c;
		bad.gridValid = 0;
		srvrender::MinimapFillMap(&bad, k.w, k.h, &e);
		CHECK(e.oy == d.oy, "%d x %d: a grid not valid was taken", k.w, k.h);
	}
	// 66 x 42: the drawn width from the grid's aspect, 190 x 4224 / 2549.504 = 314.79: 314 truncated (paddingX 3, W1's
	// broadcast [L]); rounding would give 315 (paddingX 2) [I: 2.1 says round; the truncation fits]
	{
		mm::MapInfo m;
		const VPShellCamera c = camFor(66, 42);
		srvrender::MinimapFillMap(&c, 66, 42, &m);
		const float dw = 190.0f * m.gridWorldW / m.gridWorldH;
		CHECK((int)dw == 314 && (320 - (int)dw) / 2 == 3 && (int)floorf(dw + 0.5f) == 315, "drawn width %.3f", dw);
		// the size of the fault in the panel: 5203's live box 53,11..57,17 (4.9; the tall case, pad 20 px) -> 110.85 world
		// units are 42.8 panel pixels: W7 measured the frame 40-43 px north of the EXE's (#25845)
		mm::Inputs in;
		in.map = m;
		in.panel.paddingX = 3;
		in.panel.drawnWidth = 314;
		in.box = mm::Box{53, 11, 57, 17};
		const mm::ViewRects r = mm::viewStep(in);
		const float px = 2.0f * 64.0f * 0.866f * 190.0f / (r.ymax[0] - r.ymin[0]);
		CHECK(px > 40.0f && px < 44.0f, "the fault in panel pixels %.2f", px);
		printf("grid from the camera block: 66 x 42 oy %.3f (grid %.3f), fault %.2f px\n", m.oy, c.oy, px);
	}
	printf("grid from camera: done\n");
}

// Ticket 5922: a map that does not wrap. The EXE's grid is (W + 4) x (H + 4) there (fog-of-war.md 15.2) and stock's minimap
// takes that grid's world size (minimap-server.md 4.11: read from the grid record at the game's start [C]; the EXE's
// paddingX 0 on the owner's 32 x 20 map fits 36 x 24 and not 32 x 24 [L]). Before the ticket the grid was refused and the
// defaults' 64 W taken.
// Where a plot's centre stands is asked of the EXE alone (2026-12-22, after the live run whose camera frame and rivers stood 32
// units left of stock's: until then this case built its own 160 and agreed with the fault). The grid block is the one logged on the
// 32 x 20 map (composite log, "grid constants read", EXE 4390913): samples 2304 x 1536, sx 1.0, sy 0.866, ox 1152.000, oy 665.088,
// hex-to-world (63.9986 0.0009 / 32.0000 64.0019 / 127.9986 128.0047). The x translation is 128 and not 32 + 2 x 64. The other two
// sizes take the same matrix: the EXE's translation on such a map does not depend on its size (4.11 [C]).
static void TestGridNotWrapping()
{
	auto camFor = [](int w, int h, bool wrap) {
		VPShellCamera c;
		memset(&c, 0, sizeof(c));
		const int gw = w + (wrap ? 0 : 4);
		c.gridValid = 1;
		c.wrapX = wrap ? 1 : 0;
		c.sx = 1.0f;
		c.sy = 0.866f;
		c.samplesX = 64u * (uint32_t)gw;
		c.samplesY = 64u * (uint32_t)(h + 4);
		c.ox = (float)c.samplesX * c.sx / 2.0f;
		c.oy = (float)c.samplesY * c.sy / 2.0f;
		c.h2w[0] = 63.9986f;
		c.h2w[1] = 0.0009f;
		c.h2w[4] = 32.0f;
		c.h2w[5] = 64.0019f;
		c.h2w[12] = wrap ? 32.0007f : 127.9986f;
		c.h2w[13] = wrap ? 128.0033f : 128.0047f;
		return c;
	};
	// a plot's world centre by the EXE's own matrix, scale and offsets
	auto exeCentre = [](const VPShellCamera& c, int col, int row) {
		const float q = (float)(col - (row >> 1)), r = (float)row;
		mm::Vec2 v;
		v.x = (q * c.h2w[0] + r * c.h2w[4] + c.h2w[12]) * c.sx - c.ox;
		v.y = (q * c.h2w[1] + r * c.h2w[5] + c.h2w[13]) * c.sy - c.oy;
		return v;
	};
	{
		const VPShellCamera c = camFor(32, 20, false);
		CHECK(c.samplesX == 2304 && c.samplesY == 1536 && c.ox == 1152.0f && fabsf(c.oy - 665.088f) < 0.001f, "the block is not the logged one");
		// the camera agrees with the matrix [L, both jobs' camera logs]: looking at plot (16, 0) it stands over x 0.0, at (16, 19) over 31.96
		const float x0 = exeCentre(c, 16, 0).x, x19 = exeCentre(c, 16, 19).x;
		CHECK(fabsf(x0 - 0.0f) < 0.05f && fabsf(x19 - 31.96f) < 0.05f, "the matrix against the camera: %.3f, %.3f", x0, x19);
	}
	auto stockDrawn = [](int gw, int gh) {   // 2.1: the grid's aspect against the panel's, truncated
		const float aspect = (64.0f * gw) / (64.0f * gh * 0.866f);
		return aspect >= 320.0f / 190.0f ? 320 : (int)(190.0f * aspect);
	};
	// 32 x 20: the owner's Boreal Duel (5850: field 36 x 24, 2304 x 1536 samples); 84 x 52 and 85 x 68: InlandSea.lua and
	// Europe.lua (5093: grids 88 x 56, 89 x 72). drawn, pad: stock's by 2.1's rule on the grid's own aspect
	struct Case { int w, h, drawn, pad; };
	const Case cases[] = {{32, 20, 320, 0}, {84, 52, 320, 0}, {85, 68, 271, 24}};
	for(const Case& k : cases)
	{
		const VPShellCamera c = camFor(k.w, k.h, false);
		mm::MapInfo m;
		m.wrapX = false;
		srvrender::MinimapFillMap(&c, k.w, k.h, &m);
		CHECK(m.width == k.w && m.height == k.h && !m.wrapX && m.gridWorldW == 64.0f * (k.w + 4) &&
		      fabsf(m.gridWorldH - 64.0f * (k.h + 4) * 0.866f) < 0.01f,
		      "%d x %d not wrapping: grid %.2f x %.2f, stock's is %d x %d plots", k.w, k.h, m.gridWorldW, m.gridWorldH, k.w + 4, k.h + 4);
		CHECK(fabsf(m.oy - 55.4256f * k.h / 2.0f) < 0.1f, "%d x %d not wrapping: oy %.3f", k.w, k.h, m.oy);
		// every plot's centre on the EXE's (the matrix's 63.9986 and 0.0009 against 64 and 0: under 0.25 on these sizes)
		float worst = 0;
		for(int r = 0; r < k.h; ++r)
			for(int col = 0; col < k.w; ++col)
			{
				const mm::Vec2 p = mm::plotCentre(m, col, r), e = exeCentre(c, col, r);
				worst = (std::max)(worst, (std::max)(fabsf(p.x - e.x), fabsf(p.y - e.y)));
			}
		CHECK(worst < 0.25f, "%d x %d not wrapping: a plot centre %.3f world units off the EXE's", k.w, k.h, worst);
		CHECK(stockDrawn(k.w + 4, k.h + 4) == k.drawn && (320 - k.drawn) / 2 == k.pad, "%d x %d: the case's own numbers", k.w, k.h);
		CHECK(srvrender::MinimapDrawnWidth(320, 190, k.pad, m) == k.drawn, "%d x %d not wrapping: drawn %d, stock's %d", k.w, k.h,
		      srvrender::MinimapDrawnWidth(320, 190, k.pad, m), k.drawn);
		const float aspect = m.gridWorldW / m.gridWorldH, want = (k.w + 4) / ((k.h + 4) * 0.866f);
		CHECK(fabsf(aspect - want) < 0.0001f, "%d x %d not wrapping: aspect %.4f, stock's %.4f", k.w, k.h, aspect, want);
		// no camera block: the same grid from W and H
		mm::MapInfo d;
		d.wrapX = false;
		srvrender::MinimapFillMap(nullptr, k.w, k.h, &d);
		CHECK(d.gridWorldW == m.gridWorldW && fabsf(d.gridWorldH - m.gridWorldH) < 0.2f && fabsf(d.oy - m.oy) < 0.1f,
		      "%d x %d not wrapping: defaults oy %.2f grid %.2f x %.2f", k.w, k.h, d.oy, d.gridWorldW, d.gridWorldH);
		const float dx = mm::plotCentre(d, 1, 0).x - exeCentre(c, 1, 0).x;
		CHECK(fabsf(dx) < 0.05f, "%d x %d not wrapping: defaults %.3f units off the EXE's in x", k.w, k.h, dx);
		// a matrix that is not such a map's (none yet, a wrapping map's, not a number): the rule's 128, never the foreign translation
		const float odd[] = {0.0f, 32.0007f, 160.0f, nanf("")};
		for(float tx : odd)
		{
			VPShellCamera b = c;
			b.h2w[12] = tx;
			mm::MapInfo o;
			o.wrapX = false;
			srvrender::MinimapFillMap(&b, k.w, k.h, &o);
			const float ex = mm::plotCentre(o, 1, 0).x - exeCentre(c, 1, 0).x;
			CHECK(fabsf(ex) < 0.05f, "%d x %d not wrapping: with the translation %.1f %.3f units off the EXE's in x", k.w, k.h, tx, ex);
		}
		// the grid of the other wrap is not this map's, either way round: the defaults, never its offsets (sy moved, so that a
		// grid that was taken shows)
		VPShellCamera other = camFor(k.w, k.h, true);
		other.sy = 0.9f;
		mm::MapInfo e;
		e.wrapX = false;
		srvrender::MinimapFillMap(&other, k.w, k.h, &e);
		CHECK(e.gridWorldW == d.gridWorldW && e.gridWorldH == d.gridWorldH && e.ox == d.ox && e.oy == d.oy,
		      "%d x %d not wrapping: a wrapping map's grid was taken", k.w, k.h);
		other = c;
		other.sy = 0.9f;
		mm::MapInfo wd, we;
		srvrender::MinimapFillMap(nullptr, k.w, k.h, &wd);
		srvrender::MinimapFillMap(&other, k.w, k.h, &we);
		CHECK(wd.gridWorldW == 64.0f * k.w && we.gridWorldW == wd.gridWorldW && we.gridWorldH == wd.gridWorldH && we.ox == wd.ox && we.oy == wd.oy,
		      "%d x %d wrapping: a grid with margin columns was taken", k.w, k.h);
	}
	// what the panel shows of the owner's map once all of it is explored: 2.2's padding (130 units a side) is clamped at the
	// grid's width, so the rectangle is 36 plots wide; with the old 32 plots there was no padding (2080 units)
	{
		mm::Inputs in;
		const VPShellCamera c = camFor(32, 20, false);
		in.map.wrapX = false;
		srvrender::MinimapFillMap(&c, 32, 20, &in.map);
		in.panel.drawnWidth = srvrender::MinimapDrawnWidth(320, 190, 0, in.map);
		in.box = mm::Box{0, 0, 31, 19};
		const mm::ViewRects r = mm::viewStep(in);
		CHECK(r.count == 1 && fabsf(r.xmax[0] - r.xmin[0] - 2304.0f) < 0.1f, "32 x 20 explored: %d rectangle(s), %.2f units wide", r.count,
		      r.xmax[0] - r.xmin[0]);
	}
	// the camera frame in stock's own pictures of that map (job 20261222-000422-933b, panel5922.py's frame rows): the middle of its two corners on
	// the panel is the pixel of the camera's x (the camera looks north, its frame is symmetric). Before the mend it came out at 134.8, 161.7, 157.3
	struct Seen { const char* view; mm::Box box; float cameraX, stockPx; };
	const Seen seen[] = {{"start", {11, 5, 16, 11}, -160.01f, 147.16f}, {"N-open", {0, 0, 31, 19}, 31.96f, 166.16f}, {"S-open", {0, 0, 31, 19}, 0.0f, 161.73f}};
	for(const Seen& v : seen)
	{
		mm::Inputs in;
		const VPShellCamera c = camFor(32, 20, false);
		in.map.wrapX = false;
		srvrender::MinimapFillMap(&c, 32, 20, &in.map);
		in.panel.drawnWidth = srvrender::MinimapDrawnWidth(320, 190, 0, in.map);
		in.box = v.box;
		const mm::ViewRects r = mm::viewStep(in);
		const float px = (v.cameraX - r.xmin[0]) / (r.xmax[0] - r.xmin[0]) * (float)in.panel.drawnWidth - 0.5f;   // 0 = the middle of the first texel
		CHECK(fabsf(px - v.stockPx) < 0.25f, "32 x 20 %s: the camera's x at pixel %.2f, in stock's picture %.2f", v.view, px, v.stockPx);
	}
	printf("grid not wrapping: done\n");
}

// Ticket 5207: the ice tap's mesh and the water tap's River mesh as the pass's world triangles (srv_minimap.h
// MinimapIceTriangles, MinimapRiverTriangles): the huge library bundle's ice and water members, then a refusal per check
// on synthetic meshes and records.
static void TestMeshes()
{
	std::string dir;
	if(!HugeBundleDir(&dir))
		return;
	std::string why;
	// --- the ice
	std::vector<uint8_t> raw;
	c5r::ice::Mesh ice;
	if(!ReadAll(dir + "/ice/gen0000000001.ice", &raw))
		CHECK(false, "the library bundle's ice member is needed (%s)", dir.c_str());
	else
	{
		uint32_t gen = 0, load = 0;
		CheckResult cr;
		c5r::Status s = ParseIceMesh(raw, &ice, &gen, &load, &cr);
		CHECK(s.ok(), "ParseIceMesh: %s", cr.line().c_str());
		std::vector<mm::Vec2> tri;
		CHECK(srvrender::MinimapIceTriangles(ice, &tri, &why), "ice: %s", why.c_str());
		size_t want = 0;
		for(const c5r::ice::Chunk& c : ice.chunks)
			want += 3ull * c.triangles;
		const float x0 = ice.fields.get(c5r::ice::field::kBox), y0 = ice.fields.get(c5r::ice::field::kBox + 4);
		const float x1 = ice.fields.get(c5r::ice::field::kBox + 8), y1 = ice.fields.get(c5r::ice::field::kBox + 12);
		size_t outside = 0;
		for(const mm::Vec2& v : tri)
			outside += (v.x < x0 - 0.01f || v.x > x1 + 0.01f || v.y < y0 - 0.01f || v.y > y1 + 0.01f) ? 1 : 0;
		CHECK(tri.size() == want && want > 0 && outside == 0, "ice: %zu points (want %zu), %zu outside the box", tri.size(), want,
		      outside);
		printf("meshes: the huge bundle's ice: %zu chunks, %zu triangles, box %.1f,%.1f..%.1f,%.1f\n", ice.chunks.size(), want / 3,
		       x0, y0, x1, y1);
		// refusals
		c5r::ice::Mesh b = ice;
		b.chunks[0].startIndex = (uint32_t)(b.ib.size() / 2);
		CHECK(!srvrender::MinimapIceTriangles(b, &tri, &why) && tri.empty(), "ice: a chunk past the IB was taken");
		b = ice;
		b.vb.resize(16);   // two vertices: an index past the VB
		CHECK(!srvrender::MinimapIceTriangles(b, &tri, &why), "ice: an index past the VB was taken");
		b = ice;
		b.vb.push_back(0);
		CHECK(!srvrender::MinimapIceTriangles(b, &tri, &why), "ice: a VB of not 8-byte vertices was taken");
		b = ice;
		b.fields.set(c5r::ice::field::kBox + 8, NAN);
		CHECK(!srvrender::MinimapIceTriangles(b, &tri, &why), "ice: a box that is not finite was taken");
		b = ice;
		b.chunks[0].baseVertex = -1;
		CHECK(!srvrender::MinimapIceTriangles(b, &tri, &why), "ice: a negative base vertex was taken");
		b = ice;
		b.chunks.clear();
		CHECK(srvrender::MinimapIceTriangles(b, &tri, &why) && tri.empty(), "ice: no chunk is not no ice");
	}
	// --- the rivers
	std::vector<srvrender::WaterTapRecordCopy> recs;
	if(!ReadAll(dir + "/water/load0003.wtap", &raw))
		CHECK(false, "the library bundle's water member is needed (%s)", dir.c_str());
	else
	{
		WaterTapFile wf;
		CheckResult cr;
		c5r::Status s = ParseWaterTap(raw, &wf, &cr);
		CHECK(s.ok(), "ParseWaterTap: %s", cr.line().c_str());
		srvrender::WaterTapReader rd(nullptr);
		const bool ok = s.ok() && rd.loadImage(wf.block, raw.data() + wf.imageOffset, wf.imageBytes, wf.haveCam != 0, wf.gridSeq,
		                                       wf.samplesX, wf.samplesY);
		CHECK(ok, "WaterTapReader::loadImage: %s", rd.lastWhy().c_str());
		recs = rd.records();
		std::vector<mm::Vec2> tri;
		CHECK(srvrender::MinimapRiverTriangles(recs, &tri, &why), "rivers: %s", why.c_str());
		size_t want = 0, draws = 0;
		for(const srvrender::WaterTapRecordCopy& r : recs)
			if(r.rec.system == VPWSYS_RIVER && r.rec.role == VPWROLE_DRAW)
			{
				want += r.rec.indexCount;
				draws++;
			}
		size_t outside = 0;
		for(const mm::Vec2& v : tri)   // the huge map's world: x within +-4096 (+ a hex), y within +-2328
			outside += (fabsf(v.x) > 4200.0f || fabsf(v.y) > 2400.0f) ? 1 : 0;
		CHECK(tri.size() == want && want > 0 && outside == 0, "rivers: %zu points (want %zu, %zu draws), %zu outside the world",
		      tri.size(), want, draws, outside);
		printf("meshes: the huge bundle's River mesh: %zu draw(s), %zu triangles\n", draws, want / 3);
		// refusals on a copy of the records
		auto drawIdx = [&](const std::vector<srvrender::WaterTapRecordCopy>& v) {
			for(size_t i = 0; i < v.size(); ++i)
				if(v[i].rec.system == VPWSYS_RIVER && v[i].rec.role == VPWROLE_DRAW)
					return i;
			return v.size();
		};
		const size_t di = drawIdx(recs);
		if(di < recs.size())
		{
			std::vector<srvrender::WaterTapRecordCopy> b = recs;
			b[di].rec.topology = 5;
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why) && tri.empty(), "rivers: a strip was taken");
			b = recs;
			b[di].rec.vbRecord = 0xFFFFFFFFu;
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why), "rivers: a draw without its VB was taken");
			b = recs;
			b[b[di].rec.ibRecord].rec.dxgiFormat = 0;
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why), "rivers: an IB of no index format was taken");
			b = recs;
			b[di].rec.startIndex = (uint32_t)(b[b[di].rec.ibRecord].data.size() / 4);
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why), "rivers: a draw past its IB was taken");
			b = recs;
			b[b[di].rec.vbRecord].data.resize(64);   // two vertices: an index past the VB
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why), "rivers: an index past the VB was taken");
			b = recs;
			b[di].rec.indexCount -= 1;
			CHECK(!srvrender::MinimapRiverTriangles(b, &tri, &why), "rivers: a draw of not whole triangles was taken");
		}
		std::vector<srvrender::WaterTapRecordCopy> none;
		CHECK(srvrender::MinimapRiverTriangles(none, &tri, &why) && tri.empty(), "rivers: no record is not no river");
	}
	// --- the huge state drawn with both: the river and ice layers add texels (the base inputs of TestHugeBundle are not
	// kept; a 128 x 80 ocean map with the box of 2.11 is enough to see both layers land)
	{
		std::vector<mm::Vec2> ti, tr;
		srvrender::MinimapIceTriangles(ice, &ti, &why);
		srvrender::MinimapRiverTriangles(recs, &tr, &why);
		mm::Inputs in;
		in.map.width = 128;
		in.map.height = 80;
		in.map.setDefaults();
		in.plots.assign(128 * 80, mm::Plot());
		for(mm::Plot& p : in.plots)
		{
			p.terrainClass = mm::kLand;
			p.flags = mm::kExplored;
		}
		in.box = mm::Box{-1, 0, 126, 79};
		std::string gd = Env("C5R_GAME_DIR", nullptr, "");
		c5r::gamefs::GameFiles fs;
		mm::Textures tex;
		mm::Minimap m;
		if(gd.empty() || !fs.open(c5r::gamefs::fromUtf8(gd)).ok() || !tex.load(fs).ok() || !m.init(tex).ok())
		{
			CHECK(false, "the install is needed for the Minimap textures (C5R_GAME_DIR)");
			return;
		}
		in.riverMesh = true;   // no river, no ice
		c5r::Status s = m.update(in);
		const std::vector<uint8_t> bare = m.rgba();
		in.riverTriangles = tr;
		in.iceTriangles = ti;
		in.meshKey = 1;
		bool changed = false;
		s = m.update(in, &changed);
		size_t differ = 0;
		for(size_t i = 0; i < bare.size(); i += 4)
			differ += memcmp(&bare[i], &m.rgba()[i], 3) ? 1 : 0;
		CHECK(s.ok() && changed && differ > 500, "the meshes changed %zu texels (%s)", differ, s.str().c_str());
		printf("meshes: rivers and ice drawn on an all-land huge map: %zu of %zu texels changed\n", differ, bare.size() / 4);
	}
}

int wmain(int argc, wchar_t** argv)
{
	if(argc != 3 || wcscmp(argv[1], L"--work"))
	{
		printf("usage: minimap_inputs_test --work DIR\n");
		return 2;
	}
	g_work = argv[2];
	for(wchar_t& ch : g_work)
		if(ch == L'\\')
			ch = L'/';
	CreateDirectoryW(g_work.c_str(), nullptr);
	TestFileForm();
	TestBundleLookup();   // ticket 5503
	TestHugeBundle();
	TestServerMember();   // ticket 5203
	TestFogOverride();    // ticket 5472
	TestGridFromCamera(); // 5204's follow-up
	TestGridNotWrapping(); // ticket 5922
	TestMeshes();         // ticket 5207
	{   // ticket 5207: the drawn width from the grid's aspect where width - 2 paddingX is one too wide (6.4)
		mm::MapInfo m;
		m.width = 60; m.height = 40; m.setDefaults();   // 3840 x 2438.7: 299.2 -> 299, paddingX 10
		CHECK(srvrender::MinimapDrawnWidth(320, 190, 10, m) == 299, "60 x 40: drawn %d", srvrender::MinimapDrawnWidth(320, 190, 10, m));
		m = mm::MapInfo(); m.width = 66; m.height = 42; m.setDefaults();   // 314.8 -> 314, paddingX 3
		CHECK(srvrender::MinimapDrawnWidth(320, 190, 3, m) == 314, "66 x 42");
		m = mm::MapInfo(); m.width = 87; m.height = 59; m.setDefaults();   // 303.0 -> 302 or 303: paddingX 9 decides
		const int d87 = srvrender::MinimapDrawnWidth(320, 190, 9, m);
		CHECK(d87 == 302 || d87 == 303, "87 x 59: drawn %d", d87);
		m = mm::MapInfo(); m.width = 128; m.height = 80; m.setDefaults();   // wider than the panel: 320, paddingX 0
		CHECK(srvrender::MinimapDrawnWidth(320, 190, 0, m) == 320, "128 x 80");
		// negatives: a paddingX the aspect does not give back, no grid size: width - 2 paddingX
		m = mm::MapInfo(); m.width = 60; m.height = 40; m.setDefaults();
		CHECK(srvrender::MinimapDrawnWidth(320, 190, 4, m) == 312, "60 x 40 with paddingX 4");
		mm::MapInfo z;
		CHECK(srvrender::MinimapDrawnWidth(320, 190, 10, z) == 300, "no grid size");
	}
	printf("RESULT: %d passed, %d failed, 0 skipped\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
