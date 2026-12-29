// test_units_missing_art.cpp - ticket 5080 (fork #23, research/06-tooling-and-workflows/fork23-crash-at-game-start.md 8):
// a unit type whose DATABASE has no art (a mod clash the 32-bit game starts with) does not end the game at load; it is
// named in one LOUD line and listed in full; a missing art row is drawn with the Spearman's art, as the EXE draws it
// (none without a Spearman row), a row without members (NoMembers) is not drawn. A row the database HAS that
// fails (a model in no package: ModelNotFound) kept D125's route (exit 5) until ticket 5859 (2026-12-20, D377): it is left
// out (not drawn) with one LOUD line; D125's route stays for at least 8 such rows that are more than half of the rows
// with art, and for every row with art failing (a broken install or reader). Written 2026-12-01 for this repository
// (GPL-3.0-or-later). Build: build_units_tests.py (target test_units_missing_art.exe); run: run_units_missing_art_test.py.
//
//   test_units_missing_art.exe [case ...]    every case (or the named ones); "CASE <name> PASS|FAIL <why>" per case
// Every case needs the module's install-backed fixture (C5R_GAME_DIR, C5R_EXE: the warrior's and trireme's files) and a
// WARP device; without them the program exits 99 (never a skip).
// Exit: 0 every case passed, 1 a case failed, 2 no case matched, 99 the environment is missing.
#include <windows.h>
#include <d3d11.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "srv_render_common.h"
#include "srv_render_host.h"
#include "srv_render_scene.h"
#include "units/srv_units_core.h"

#include "srv_options.h"

// server.exe's SrvOptions() (server/src/srv_options.cpp) for the render units: every option at its default
static Vp64Opt::Options g_options;
const Vp64Opt::Options& SrvOptions() { return g_options; }

using namespace srvunits;
namespace cu = c5r::units;

namespace {

std::vector<std::string> g_log;
std::string g_fail;
ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;
std::string g_game, g_exe;

void Log(const char* line) { g_log.push_back(line); }

#define EXPECT(c)                                                                                                          \
	do                                                                                                                     \
	{                                                                                                                      \
		if(!(c))                                                                                                           \
		{                                                                                                                  \
			char b_[512];                                                                                                  \
			snprintf(b_, sizeof(b_), "line %d: %s", __LINE__, #c);                                                       \
			g_fail = b_;                                                                                                   \
			return false;                                                                                                  \
		}                                                                                                                  \
	} while(0)

size_t LogCount(const std::string& needle)
{
	size_t n = 0;
	for(const std::string& l : g_log)
		n += l.find(needle) != std::string::npos;
	return n;
}

// The first log line holding `needle` ("" when none)
std::string LogLine(const std::string& needle)
{
	for(const std::string& l : g_log)
		if(l.find(needle) != std::string::npos)
			return l;
	return std::string();
}

struct FakePort : FeedPort
{
	std::vector<SrvFeed::UnitRecord> units;
	std::vector<SrvFeed::PlayerRecord> players;
	uint32_t gen = 0;
	void copyUnits(std::vector<SrvFeed::UnitRecord>& out, uint32_t& g) override
	{
		out = units;
		g = gen;
	}
	void copyPlayers(std::vector<SrvFeed::PlayerRecord>& out) override { out = players; }
	bool unitDatabase(std::wstring& p, uint32_t& g) override
	{
		p = L"test.db";
		g = 1;
		return true;
	}
};

SrvFeed::UnitRecord Rec(int owner, int id, int type, int plot)
{
	SrvFeed::UnitRecord r;
	memset(&r, 0, sizeof(r));
	r.owner = (int8_t)owner;
	r.id = id;
	r.unitType = type;
	r.plot = plot;
	r.facing = 2;
	r.flags = cu::kFlagVisible;
	r.maxHP = 100;
	return r;
}

SrvFeed::PlayerRecord Player(int p)
{
	SrvFeed::PlayerRecord r;
	memset(&r, 0, sizeof(r));
	r.player = (int8_t)p;
	r.team = (int8_t)p;
	r.alive = 1;
	r.colour = 3;
	r.civilization = 5;
	r.era = 0;
	r.artStyle = 5;
	return r;
}

SrvFeed::Event Created(uint32_t seq, int owner, int id, int type, int plot)
{
	SrvFeed::Event e;
	memset(&e, 0, sizeof(e));
	e.seq = seq;
	e.kind = SrvFeed::kUnitCreated;
	e.plot = plot;
	e.turn = 1;
	e.a[0] = owner;
	e.a[1] = id;
	e.a[2] = type;
	return e;
}

std::string Tsv(const std::vector<std::vector<std::string>>& rows)
{
	std::string s;
	for(const auto& r : rows)
	{
		for(size_t i = 0; i < r.size(); ++i)
			s += (i ? "\t" : "") + r[i];
		s += "\n";
	}
	return s;
}

typedef std::vector<std::vector<std::string>> Rows;

// The database of a case: the 4352 fixture's warrior (ID 7) and trireme (ID 8) with their art (unless `noFixtureArt`),
// plus the case's own Units rows and art rows.
struct DbSpec
{
	Rows units, infos, infoMembers, members;
	bool noFixtureArt = false;
	bool spearman = false;   // UNIT_SPEARMAN (ID 6) with the stock Spearman's art rows (the EXE's default for a missing row)
};

std::unique_ptr<c5m::TsvTables> MakeDb(const DbSpec& sp)
{
	std::unique_ptr<c5m::TsvTables> db(new c5m::TsvTables());
	c5m::Error e;
	Rows units = {{"ID", "Type", "UnitArtInfo", "UnitArtInfoCulturalVariation", "UnitArtInfoEraVariation"},
	              {"7", "UNIT_WARRIOR", "ART_DEF_UNIT__WARRIOR", "0", "0"},
	              {"8", "UNIT_TRIREME", "ART_DEF_UNIT_TRIREME", "0", "0"}};
	if(sp.spearman)
		units.push_back({"6", "UNIT_SPEARMAN", "ART_DEF_UNIT_SPEARMAN", "0", "0"});
	units.insert(units.end(), sp.units.begin(), sp.units.end());
	Rows infos = {{"Type", "Formation", "DamageStates"}};
	Rows infoMembers = {{"UnitInfoType", "UnitMemberInfoType", "NumMembers"}};
	Rows members = {{"Type", "Scale", "ZOffset", "Domain", "Model", "MaterialTypeTag"}};
	if(!sp.noFixtureArt)
	{
		infos.push_back({"ART_DEF_UNIT__WARRIOR", "Warrior", "1"});
		infos.push_back({"ART_DEF_UNIT_TRIREME", "\\N", "3"});
		infoMembers.push_back({"ART_DEF_UNIT__WARRIOR", "ART_DEF_UNIT_MEMBER_WARRIOR_V2", "3"});
		infoMembers.push_back({"ART_DEF_UNIT__WARRIOR", "ART_DEF_UNIT_MEMBER_WARRIOR", "6"});
		infoMembers.push_back({"ART_DEF_UNIT__WARRIOR", "ART_DEF_UNIT_MEMBER_WARRIOR_V4", "3"});
		infoMembers.push_back({"ART_DEF_UNIT_TRIREME", "ART_DEF_UNIT_MEMBER_TRIREME", "1"});
		members.push_back({"ART_DEF_UNIT_MEMBER_WARRIOR_V2", "0.14000000059604645", "\\N", "", "Assets/Units/Warrior/Warrior_V2.fxsxml", "CLOTH"});
		members.push_back({"ART_DEF_UNIT_MEMBER_WARRIOR", "0.14000000059604645", "\\N", "", "Assets/Units/Warrior/Warrior.fxsxml", "CLOTH"});
		members.push_back({"ART_DEF_UNIT_MEMBER_WARRIOR_V4", "0.14000000059604645", "\\N", "", "Assets/Units/Warrior/Warrior_V4.fxsxml", "CLOTH"});
		members.push_back({"ART_DEF_UNIT_MEMBER_TRIREME", "0.07000000029802322", "\\N", "Sea", "Assets/Units/Trireme/Trireme.fxsxml", "WOOD"});
	}
	Rows combats = {{"UnitMemberType", "EnableActions"},
	                {"ART_DEF_UNIT_MEMBER_WARRIOR_V2", "Idle Attack RunCharge AttackCity Death BombardDefend Run Fortify CombatReady"},
	                {"ART_DEF_UNIT_MEMBER_WARRIOR", "Idle Attack RunCharge AttackCity Death BombardDefend Run Fortify CombatReady"},
	                {"ART_DEF_UNIT_MEMBER_WARRIOR_V4", "Idle Attack RunCharge AttackCity Death BombardDefend Run Fortify CombatReady"},
	                {"ART_DEF_UNIT_MEMBER_TRIREME", "Idle Attack AttackCity Death BombardDefend Run Fortify CombatReady"}};
	if(sp.spearman)   // the stock rows (Civ5ArtDefines_Units.xml / _UnitMembers.xml: Phalanx, 4 + 5 + 3 figures)
	{
		infos.push_back({"ART_DEF_UNIT_SPEARMAN", "Phalanx", "1"});
		const char* m[3][3] = {{"ART_DEF_UNIT_MEMBER_SPEARMAN_V2", "4", "Assets/Units/Spearman/Spearman_V2.fxsxml"},
		                       {"ART_DEF_UNIT_MEMBER_SPEARMAN", "5", "Assets/Units/Spearman/Spearman.fxsxml"},
		                       {"ART_DEF_UNIT_MEMBER_SPEARMAN_V3", "3", "Assets/Units/Spearman/Spearman_V3.fxsxml"}};
		for(int i = 0; i < 3; ++i)
		{
			infoMembers.push_back({"ART_DEF_UNIT_SPEARMAN", m[i][0], m[i][1]});
			members.push_back({m[i][0], "0.14", "\\N", "", m[i][2], "CLOTH"});
			combats.push_back({m[i][0], "Idle Attack RunCharge AttackCity Death BombardDefend Run Fortify CombatReady"});
		}
	}
	infos.insert(infos.end(), sp.infos.begin(), sp.infos.end());
	infoMembers.insert(infoMembers.end(), sp.infoMembers.begin(), sp.infoMembers.end());
	members.insert(members.end(), sp.members.begin(), sp.members.end());
	db->add("Units", Tsv(units), &e);
	db->add("ArtDefine_UnitInfos", Tsv(infos), &e);
	db->add("ArtDefine_UnitInfoMemberInfos", Tsv(infoMembers), &e);
	db->add("ArtDefine_UnitMemberInfos", Tsv(members), &e);
	db->add("ArtDefine_UnitMemberCombats", Tsv(combats), &e);
	db->add("Builds", Tsv({{"ID", "Type", "EntityEvent"}, {"0", "BUILD_ROAD", "BUILD"}}), &e);
	db->add("Eras", Tsv({{"ID", "Type", "ArtPrefix"}, {"0", "ERA_ANCIENT", "ANCIENT"}}), &e);
	db->add("Civilizations", Tsv({{"ID", "Type", "ArtStyleType", "ArtStyleSuffix"}, {"5", "CIVILIZATION_POLYNESIA", "ARTSTYLE_POLYNESIAN", "_MED"}}), &e);
	db->add("MinorCivilizations", Tsv({{"ID", "Type", "ArtStyleType", "ArtStyleSuffix"}}), &e);
	db->add("PlayerColors", Tsv({{"ID", "Type", "SecondaryColor"}, {"3", "PLAYERCOLOR_POLYNESIA", "COLOR_P"}}), &e);
	db->add("Colors", Tsv({{"Type", "Red", "Green", "Blue", "Alpha"}, {"COLOR_P", "0.851", "0.349", "0.0", "1.0"}}), &e);
	db->add("ArtStyleTypes", Tsv({{"ID", "Type"}, {"5", "ARTSTYLE_POLYNESIAN"}}), &e);
	return db;
}

EnvOpener EnvOf(const DbSpec& sp)
{
	return [sp](const std::wstring&, Env& out, std::string& why) {
		const c5r::Status s = out.gf.open(c5r::gamefs::fromUtf8(g_game));
		if(!s.ok())
		{
			why = s.str();
			return false;
		}
		out.db = MakeDb(sp);
		out.exe = c5r::gamefs::fromUtf8(g_exe);
		out.install = c5r::gamefs::fromUtf8(g_game);
		return true;
	};
}

// fork #23's state: a Units row whose UnitArtInfo names an ArtDefine_UnitInfos row the database lacks
void AddMissingRow(DbSpec& sp, const std::string& id, const std::string& type)
{
	sp.units.push_back({id, type, "ART_DEF_" + type.substr(5) + "_ROW_LOST_5080", "0", "0"});
}

// a row the database HAS whose one member's model is in no package: ModelNotFound, a real art fault
void AddBrokenRow(DbSpec& sp, const std::string& id, const std::string& type)
{
	const std::string row = "ART_DEF_" + type.substr(5) + "_NO_MODEL", member = "ART_DEF_UNIT_MEMBER_" + type.substr(5) + "_NO_MODEL";
	sp.units.push_back({id, type, row, "0", "0"});
	sp.infos.push_back({row, "\\N", "1"});
	sp.infoMembers.push_back({row, member, "1"});
	sp.members.push_back({member, "0.1", "\\N", "", "Assets/Units/NoSuchUnit5080/NoSuchUnit5080.fxsxml", "CLOTH"});
}

struct Host
{
	FakePort port;
	std::unique_ptr<SceneUnits> u;
	UnitsHostProbe* probe = nullptr;
	double t = 1000;
	explicit Host(const DbSpec& sp)
	{
		port.players = {Player(0)};
		u = MakeSceneUnitsWith(UnitsOptions(), port, EnvOf(sp), Log, [this]() { return t; });
		probe = dynamic_cast<UnitsHostProbe*>(u.get());
	}
	void precheck()
	{
		u->poll();
		probe->waitPrecheck();
	}
};

// A flat synthetic height field: 10 x 12 plots, a hex lattice of 64 x 64 units, height 0 (test_scene_units.cpp's Grid).
c5r::heightfield::HeightGrid Grid()
{
	c5r::heightfield::HeightGrid g;
	g.mapW = 10;
	g.mapH = 12;
	g.samplesX = g.mapW * 64;
	g.samplesY = g.mapH * 64;
	g.h.assign((size_t)g.samplesX * g.samplesY, 0);
	g.waterZ = -5.0f;
	g.hexToWorld[0] = 64;
	g.hexToWorld[4] = 32;
	g.hexToWorld[5] = 64;
	g.hexToWorld[10] = 1;
	g.hexToWorld[15] = 1;
	return g;
}

// A camera looking down at (cx, cy, 0) from 120 units south and 160 up (test_scene_units.cpp's LookAt).
UnitsCamera LookAt(float cx, float cy)
{
	UnitsCamera c;
	const float eye[3] = {cx, cy - 120, 160}, at[3] = {cx, cy, 0}, up[3] = {0, 0, 1};
	float z[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
	float n = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
	for(float& v : z)
		v /= n;
	float x[3] = {up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0]};
	n = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
	for(float& v : x)
		v /= n;
	const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
	const float v[16] = {x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0,
	                     -(x[0] * eye[0] + x[1] * eye[1] + x[2] * eye[2]), -(y[0] * eye[0] + y[1] * eye[1] + y[2] * eye[2]),
	                     -(z[0] * eye[0] + z[1] * eye[1] + z[2] * eye[2]), 1};
	memcpy(c.view, v, sizeof(v));
	const float ys = 1.0f / std::tan(3.14159265f / 8), zn = 1, zf = 2000;
	const float p[16] = {ys, 0, 0, 0, 0, ys, 0, 0, 0, 0, zf / (zf - zn), 1, 0, 0, -zn * zf / (zf - zn), 0};
	memcpy(c.proj, p, sizeof(p));
	c.camWorld[0] = x[0];
	c.camWorld[1] = x[1];
	c.camWorld[2] = x[2];
	c.camWorld[4] = y[0];
	c.camWorld[5] = y[1];
	c.camWorld[6] = y[2];
	c.camWorld[8] = z[0];
	c.camWorld[9] = z[1];
	c.camWorld[10] = z[2];
	c.camWorld[12] = eye[0];
	c.camWorld[13] = eye[1];
	c.camWorld[14] = eye[2];
	c.camWorld[15] = 1;
	c.frameId = 41;
	return c;
}

struct Target
{
	ID3D11Texture2D* rt = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	ID3D11Texture2D* ds = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;
	uint32_t w = 256, h = 256;
	Target()
	{
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = w;
		d.Height = h;
		d.MipLevels = d.ArraySize = 1;
		d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		d.SampleDesc.Count = 1;
		d.BindFlags = D3D11_BIND_RENDER_TARGET;
		g_dev->CreateTexture2D(&d, nullptr, &rt);
		g_dev->CreateRenderTargetView(rt, nullptr, &rtv);
		d.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		g_dev->CreateTexture2D(&d, nullptr, &ds);
		g_dev->CreateDepthStencilView(ds, nullptr, &dsv);
		const float c[4] = {0, 0, 0, 0};
		g_ctx->ClearRenderTargetView(rtv, c);
		g_ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
	}
	size_t covered()
	{
		D3D11_TEXTURE2D_DESC d;
		rt->GetDesc(&d);
		d.Usage = D3D11_USAGE_STAGING;
		d.BindFlags = 0;
		d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		ID3D11Texture2D* s = nullptr;
		if(FAILED(g_dev->CreateTexture2D(&d, nullptr, &s)))
			return 0;
		g_ctx->CopyResource(s, rt);
		D3D11_MAPPED_SUBRESOURCE m;
		size_t n = 0;
		if(SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &m)))
		{
			for(uint32_t y = 0; y < h; ++y)
				for(uint32_t x = 0; x < w; ++x)
					n += ((const uint8_t*)m.pData)[y * m.RowPitch + x * 4 + 3] != 0;
			g_ctx->Unmap(s, 0);
		}
		s->Release();
		return n;
	}
	~Target()
	{
		if(dsv)
			dsv->Release();
		if(ds)
			ds->Release();
		if(rtv)
			rtv->Release();
		if(rt)
			rt->Release();
	}
};

// D125's route as the host's loop runs it: the units into a Scene, UnitsFatalStep twice (the case's last step: the units
// go with the scene). The fatal hook's calls.
int g_fatalCalls = 0, g_fatalCode = -1;
std::string g_fatalWhy;
void FatalHook(int code, const char* why)
{
	g_fatalCalls++;
	g_fatalCode = code;
	g_fatalWhy = why ? why : "";
}
void RunFatalStep(Host& h)
{
	g_fatalCalls = 0;
	g_fatalCode = -1;
	g_fatalWhy.clear();
	srvrender::Scene scene;
	scene.setUnits(std::move(h.u));
	bool done = false;
	srvrender::UnitsFatalStep(scene, FatalHook, done);
	srvrender::UnitsFatalStep(scene, FatalHook, done);
}

// ------------------------------------------------------------------------------------------------------------ cases
// fork #23: one Units row whose art row the database lacks, and no Spearman row to draw it with. The pre-check passes, the
// type is named (LOUD) and listed; no fatal; a frame with the warrior and a unit of that type draws the warrior and refuses
// the other (once per type).
bool CaseMissingRowContinues()
{
	DbSpec sp;
	AddMissingRow(sp, "9", "UNIT_AMAZONAS");
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(h.probe->core().counters().byStatus[(int)Status::kPrecheckFailed] == 0);
	EXPECT(LogCount(" 0 failed, 1 types without art in the database (1 rows not drawn), 0 warnings") == 1);
	const std::string loud = LogLine("LOUD: units: pre-check: 1 unit types have no art in the game's database; the game goes on");
	EXPECT(!loud.empty());
	EXPECT(loud.find("UNIT_AMAZONAS (not drawn: NoArtRow: no ArtDefine_UnitInfos row ART_DEF_AMAZONAS_ROW_LOST_5080 (UNIT_AMAZONAS))") !=
	       std::string::npos);
	EXPECT(loud.find("the game goes on") != std::string::npos && loud.find("Logs/Database.log") != std::string::npos);
	EXPECT(loud.find(" more") == std::string::npos);
	EXPECT(LogCount("units: pre-check: no art in the database: UNIT_AMAZONAS style '") == 1);
	EXPECT(LogCount("LOUD: units: PrecheckFailed") == 0);
	// the frame: the warrior (0, 1001) at plot (2, 2) and an Amazonas (0, 1002) beside it
	h.port.units = {Rec(0, 1001, 7, 2 * 10 + 2), Rec(0, 1002, 9, 2 * 10 + 3)};
	SrvFeed::Batch b;
	b.events = {Created(1, 0, 1001, 7, 22), Created(2, 0, 1002, 9, 23)};
	b.width = 10;
	b.height = 8;
	h.u->feed(b);
	h.u->setDevice(g_dev);
	Target t;
	const c5r::heightfield::HeightGrid g = Grid();
	float cx = 0, cy = 0;
	EXPECT(cu::plotCentre(g, 2, 2, cx, cy).ok());
	const UnitsCamera cam = LookAt(cx, cy);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	EXPECT(h.probe->lastBuilt().copies[1].units.size() == 2);
	EXPECT(h.probe->core().counters().drawnUnits == 2);   // the warrior, once per frame
	EXPECT(t.covered() > 50);
	EXPECT(h.probe->core().counters().byStatus[(int)Status::kUnitRefused] == 2);
	EXPECT(LogCount("LOUD: units: UnitRefused: unit (0, 1002) UNIT_AMAZONAS: NoArtRow") == 1);
	EXPECT(!h.u->failed(why) && h.u->ready());
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 0);
	return true;
}

// The target's bytes (R8G8B8A8, rows packed)
std::vector<uint8_t> Bytes(Target& t)
{
	std::vector<uint8_t> out;
	D3D11_TEXTURE2D_DESC d;
	t.rt->GetDesc(&d);
	d.Usage = D3D11_USAGE_STAGING;
	d.BindFlags = 0;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D* s = nullptr;
	if(FAILED(g_dev->CreateTexture2D(&d, nullptr, &s)))
		return out;
	g_ctx->CopyResource(s, t.rt);
	D3D11_MAPPED_SUBRESOURCE m;
	if(SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &m)))
	{
		for(uint32_t y = 0; y < t.h; ++y)
			out.insert(out.end(), (const uint8_t*)m.pData + y * m.RowPitch, (const uint8_t*)m.pData + y * m.RowPitch + t.w * 4);
		g_ctx->Unmap(s, 0);
	}
	s->Release();
	return out;
}

// One unit (0, 1002) of `type` at plot (2, 2), two frames; the target's bytes after the second.
bool DrawOne(Host& h, int type, Target& t, std::vector<uint8_t>& bytes)
{
	h.port.units = {Rec(0, 1002, type, 2 * 10 + 2)};
	SrvFeed::Batch b;
	b.events = {Created(1, 0, 1002, type, 22)};
	b.width = 10;
	b.height = 8;
	h.u->feed(b);
	h.u->setDevice(g_dev);
	const c5r::heightfield::HeightGrid g = Grid();
	float cx = 0, cy = 0;
	EXPECT(cu::plotCentre(g, 2, 2, cx, cy).ok());
	const UnitsCamera cam = LookAt(cx, cy);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	bytes = Bytes(t);
	return true;
}

// fork #23 as the EXE shows it (fork23-crash-at-game-start.md 8, [L] stock): a missing art row with the Spearman's rows
// present is drawn with the Spearman's art. The pre-check passes and names the type; a frame of the Amazonas alone gives
// the same pixels as a frame of a real Spearman (same owner, id and plot: the same seed, formation and clip).
bool CaseMissingRowDrawnAsSpearman()
{
	DbSpec sp;
	sp.spearman = true;
	AddMissingRow(sp, "9", "UNIT_AMAZONAS");
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(LogCount(" 0 failed, 1 types without art in the database (0 rows not drawn), 0 warnings") == 1);
	const std::string loud = LogLine("LOUD: units: pre-check: 1 unit types have no art in the game's database; the game goes on");
	EXPECT(!loud.empty());
	EXPECT(loud.find("UNIT_AMAZONAS (ArtRowDefault: no ArtDefine_UnitInfos row ART_DEF_AMAZONAS_ROW_LOST_5080 (UNIT_AMAZONAS): drawn "
	                 "with ART_DEF_UNIT_SPEARMAN, as the EXE draws it)") != std::string::npos);
	EXPECT(LogCount("units: pre-check: no art in the database: UNIT_AMAZONAS style '") == 1);
	EXPECT(LogCount("units: pre-check warning (the unit is drawn)") == 0);
	Target ta;
	std::vector<uint8_t> amazonas;
	if(!DrawOne(h, 9, ta, amazonas))
		return false;
	EXPECT(h.probe->core().counters().drawnUnits == 2 && h.probe->core().counters().byStatus[(int)Status::kUnitRefused] == 0);
	const size_t px = ta.covered();
	EXPECT(px > 50);
	EXPECT(!h.u->failed(why) && h.u->ready());
	// the same frame with a real Spearman
	DbSpec sp2;
	sp2.spearman = true;
	Host h2(sp2);
	h2.precheck();
	EXPECT(h2.probe->precheckPassed());
	Target tb;
	std::vector<uint8_t> spearman;
	if(!DrawOne(h2, 6, tb, spearman))
		return false;
	EXPECT(tb.covered() == px && spearman == amazonas);
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 0);
	return true;
}

// An art row present without its member rows (NoMembers) is a state of the database too: not fatal.
bool CaseMissingMembersContinues()
{
	DbSpec sp;
	sp.units.push_back({"9", "UNIT_HOLLOW", "ART_DEF_UNIT_HOLLOW", "0", "0"});
	sp.infos.push_back({"ART_DEF_UNIT_HOLLOW", "\\N", "1"});
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(LogCount("LOUD: units: pre-check: 1 unit types have no art in the game's database") == 1);
	EXPECT(LogCount("UNIT_HOLLOW (not drawn: NoMembers: no ArtDefine_UnitInfoMemberInfos rows for ART_DEF_UNIT_HOLLOW)") == 1);
	EXPECT(LogCount("units: pre-check: no art in the database: UNIT_HOLLOW style '") == 1);
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 0);
	return true;
}

// Seven types without art: the LOUD line names the first five and "2 more"; all seven are listed; one LOUD line only.
bool CaseManyMissingNamedAndListed()
{
	DbSpec sp;
	const char* types[] = {"UNIT_MA", "UNIT_MB", "UNIT_MC", "UNIT_MD", "UNIT_ME", "UNIT_MF", "UNIT_MG"};
	for(int i = 0; i < 7; ++i)
		AddMissingRow(sp, std::to_string(20 + i), types[i]);
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(LogCount("LOUD: units: pre-check: ") == 1);
	const std::string loud = LogLine("LOUD: units: pre-check: 7 unit types have no art");
	EXPECT(!loud.empty());
	for(int i = 0; i < 5; ++i)
		EXPECT(loud.find(std::string(types[i]) + " (not drawn: NoArtRow") != std::string::npos);
	EXPECT(loud.find("UNIT_MF") == std::string::npos && loud.find("; and 2 more; all listed below") != std::string::npos);
	for(int i = 0; i < 7; ++i)
		EXPECT(LogCount(std::string("units: pre-check: no art in the database: ") + types[i] + " ") == 1);
	EXPECT(LogCount(", 7 types without art in the database (7 rows not drawn)") == 1);
	return true;
}

// Ticket 5859 (D377): a row the database HAS whose model is in no package (a mod's slip) is left out, not the game's end:
// the pre-check passes, one LOUD line names the row and its fault, the row is listed; beside it a missing row is still
// named LOUD (5080). A frame with the warrior and a unit of the broken type draws the warrior and refuses the other (once
// per type and code, as prepare refuses any unit whose row failed); no fatal. Before 5859: D125's route (exit 5).
bool CaseBrokenRowLeftOut()
{
	DbSpec sp;
	AddBrokenRow(sp, "9", "UNIT_BROKEN");
	AddMissingRow(sp, "10", "UNIT_AMAZONAS");
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(h.probe->core().counters().byStatus[(int)Status::kPrecheckFailed] == 0);
	EXPECT(LogCount("LOUD: units: PrecheckFailed") == 0);
	EXPECT(LogCount("LOUD: units: pre-check: 1 unit types have no art in the game's database") == 1);
	EXPECT(LogCount("art rows, 1 failed and left out, 1 types without art in the database (1 rows not drawn)") == 1);
	EXPECT(LogCount("LOUD: units: pre-check: 1 art rows failed and are left out") == 1);
	const std::string loud = LogLine("LOUD: units: pre-check: 1 art rows failed and are left out");
	EXPECT(loud.find("the game goes on") != std::string::npos);
	EXPECT(loud.find("UNIT_BROKEN (ART_DEF_BROKEN_NO_MODEL, style '") != std::string::npos);
	EXPECT(loud.find("ModelNotFound") != std::string::npos && loud.find(" more") == std::string::npos);
	EXPECT(loud.find("(ticket 5859)") != std::string::npos);
	EXPECT(LogCount("units: pre-check: left out: UNIT_BROKEN ART_DEF_BROKEN_NO_MODEL style '") == 1);
	// the frame: the warrior (0, 1001) at plot (2, 2) and a UNIT_BROKEN (0, 1002) beside it
	h.port.units = {Rec(0, 1001, 7, 2 * 10 + 2), Rec(0, 1002, 9, 2 * 10 + 3)};
	SrvFeed::Batch b;
	b.events = {Created(1, 0, 1001, 7, 22), Created(2, 0, 1002, 9, 23)};
	b.width = 10;
	b.height = 8;
	h.u->feed(b);
	h.u->setDevice(g_dev);
	Target t;
	const c5r::heightfield::HeightGrid g = Grid();
	float cx = 0, cy = 0;
	EXPECT(cu::plotCentre(g, 2, 2, cx, cy).ok());
	const UnitsCamera cam = LookAt(cx, cy);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
	EXPECT(h.probe->lastBuilt().copies[1].units.size() == 2);
	EXPECT(h.probe->core().counters().drawnUnits == 2);   // the warrior, once per frame
	EXPECT(t.covered() > 50);
	EXPECT(h.probe->core().counters().byStatus[(int)Status::kUnitRefused] == 2);
	EXPECT(LogCount("LOUD: units: UnitRefused: unit (0, 1002) UNIT_BROKEN: ModelNotFound") == 1);
	EXPECT(!h.u->failed(why) && h.u->ready());
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 0);
	return true;
}

// Ticket 5859: seven broken rows beside two good ones: one LOUD line names the first five and "2 more"; all seven listed.
bool CaseBrokenRowsNamedAndListed()
{
	DbSpec sp;
	const char* types[] = {"UNIT_BA", "UNIT_BB", "UNIT_BC", "UNIT_BD", "UNIT_BE", "UNIT_BF", "UNIT_BG"};
	for(int i = 0; i < 7; ++i)
		AddBrokenRow(sp, std::to_string(20 + i), types[i]);
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
	EXPECT(LogCount("LOUD: units: pre-check: ") == 1);
	const std::string loud = LogLine("LOUD: units: pre-check: 7 art rows failed and are left out");
	EXPECT(!loud.empty());
	for(int i = 0; i < 5; ++i)
		EXPECT(loud.find(std::string(types[i]) + " (ART_DEF_" + (types[i] + 5) + "_NO_MODEL") != std::string::npos);
	EXPECT(loud.find("UNIT_BF") == std::string::npos && loud.find("; and 2 more; all listed below") != std::string::npos);
	for(int i = 0; i < 7; ++i)
		EXPECT(LogCount(std::string("units: pre-check: left out: ") + types[i] + " ") == 1);
	EXPECT(LogCount("9 art rows, 7 failed and left out, 0 warnings") == 1);
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 0);
	return true;
}

// Extra unit types drawn with the warrior's art row: one more good entry each (an entry is a distinct type and art row)
void AddGoodRows(DbSpec& sp, int n)
{
	for(int i = 0; i < n; ++i)
		sp.units.push_back({std::to_string(40 + i), "UNIT_GOOD" + std::to_string(i), "ART_DEF_UNIT__WARRIOR", "0", "0"});
}

// Ticket 5859, the bound: at least 8 broken rows and more than half of the rows with art is a broken install or reader,
// not a mod's slip: D125's route (exit 5) as before 5859. Exactly half (8 of 16) is still left out.
bool CaseBrokenRowsMostFatal()
{
	{
		DbSpec sp;   // 8 broken, 2 good: 8 of 10
		for(int i = 0; i < 8; ++i)
			AddBrokenRow(sp, std::to_string(20 + i), "UNIT_B" + std::to_string(i));
		Host h(sp);
		h.precheck();
		std::string why;
		EXPECT(h.u->failed(why) && !h.probe->precheckPassed());
		EXPECT(why.find("pre-check: 8 of 10 art rows failed: UNIT_B0") != std::string::npos);
		EXPECT(why.find("ModelNotFound") != std::string::npos && why.find("ticket 5859") != std::string::npos);
		EXPECT(LogCount("LOUD: units: PrecheckFailed: pre-check: 8 of 10 ") == 1);
		EXPECT(LogCount("failed and are left out") == 0);
		RunFatalStep(h);
		EXPECT(g_fatalCalls == 1 && g_fatalCode == 5 && g_fatalWhy.find("art rows failed: UNIT_B0") != std::string::npos);
	}
	{
		g_log.clear();
		DbSpec sp;   // 8 broken, 8 good: exactly half, left out
		for(int i = 0; i < 8; ++i)
			AddBrokenRow(sp, std::to_string(20 + i), "UNIT_B" + std::to_string(i));
		AddGoodRows(sp, 6);
		Host h(sp);
		h.precheck();
		std::string why;
		EXPECT(!h.u->failed(why) && h.probe->precheckPassed());
		EXPECT(LogCount("16 art rows, 8 failed and left out") == 1);
		EXPECT(LogCount("LOUD: units: pre-check: 8 art rows failed and are left out") == 1);
		RunFatalStep(h);
		EXPECT(g_fatalCalls == 0);
	}
	{
		g_log.clear();
		DbSpec sp;   // 9 broken, 8 good: more than half
		for(int i = 0; i < 9; ++i)
			AddBrokenRow(sp, std::to_string(20 + i), "UNIT_B" + std::to_string(i));
		AddGoodRows(sp, 6);
		Host h(sp);
		h.precheck();
		std::string why;
		EXPECT(h.u->failed(why) && why.find("pre-check: 9 of 17 art rows failed") != std::string::npos);
		RunFatalStep(h);
		EXPECT(g_fatalCalls == 1 && g_fatalCode == 5);
	}
	return true;
}

// Ticket 5859: every row the database has art for fails (here the only one; the fixture's two lack art): no unit could be
// drawn, a broken read, not one bad row: D125's route.
bool CaseEveryRowBrokenFatal()
{
	DbSpec sp;
	sp.noFixtureArt = true;
	AddBrokenRow(sp, "9", "UNIT_BROKEN");
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(h.u->failed(why) && !h.probe->precheckPassed());
	EXPECT(why.find("pre-check: 1 of 3 art rows failed: UNIT_BROKEN") != std::string::npos);
	EXPECT(why.find("every art row the database has") != std::string::npos);
	EXPECT(LogCount("failed and are left out") == 0);
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 1 && g_fatalCode == 5);
	return true;
}

// No type has art at all (the art tables read empty): not a mod clash but a broken read: D125's route.
bool CaseNoArtAtAllFatal()
{
	DbSpec sp;
	sp.noFixtureArt = true;
	Host h(sp);
	h.precheck();
	std::string why;
	EXPECT(h.u->failed(why) && !h.probe->precheckPassed());
	EXPECT(why.find("pre-check: no art row reached: all 2 unit types lack art in the database (first: UNIT_TRIREME: NoArtRow") !=
	       std::string::npos);
	RunFatalStep(h);
	EXPECT(g_fatalCalls == 1 && g_fatalCode == 5);
	return true;
}

struct Case
{
	const char* name;
	bool (*fn)();
};
const Case kCases[] = {
    {"missing_row_continues", CaseMissingRowContinues},
    {"missing_row_drawn_as_spearman", CaseMissingRowDrawnAsSpearman},
    {"missing_members_continues", CaseMissingMembersContinues},
    {"many_missing_named_and_listed", CaseManyMissingNamedAndListed},
    {"broken_row_left_out", CaseBrokenRowLeftOut},
    {"broken_rows_named_and_listed", CaseBrokenRowsNamedAndListed},
    {"broken_rows_most_fatal", CaseBrokenRowsMostFatal},
    {"every_row_broken_fatal", CaseEveryRowBrokenFatal},
    {"no_art_at_all_fatal", CaseNoArtAtAllFatal},
};

}  // namespace

int main(int argc, char** argv)
{
	const char* gd = getenv("C5R_GAME_DIR");
	const char* ex = getenv("C5R_EXE");
	g_game = gd ? gd : "";
	g_exe = ex ? ex : "";
	bool any = false;
	for(const Case& c : kCases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			want |= !strcmp(argv[i], c.name);
		any |= want;
	}
	if(!any)
	{
		printf("test_units_missing_art: no case matches\n");
		return 2;
	}
	if(g_game.empty() || g_exe.empty())
	{
		printf("test_units_missing_art: C5R_GAME_DIR and C5R_EXE must name the install and its CivilizationV_DX11.exe\n");
		return 99;
	}
	const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
	if(FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &g_dev, nullptr, &g_ctx)))
	{
		printf("test_units_missing_art: no WARP device\n");
		return 99;
	}
	int fails = 0, run = 0;
	for(const Case& c : kCases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			want |= !strcmp(argv[i], c.name);
		if(!want)
			continue;
		g_log.clear();
		g_fail.clear();
		const bool ok = c.fn();
		run++;
		fails += ok ? 0 : 1;
		printf("CASE %s %s%s%s\n", c.name, ok ? "PASS" : "FAIL", ok ? "" : " ", g_fail.c_str());
		if(!ok)
			for(const std::string& l : g_log)
				printf("    log: %s\n", l.c_str());
		fflush(stdout);
	}
	g_ctx->Release();
	g_dev->Release();
	printf("test_units_missing_art: %d of %d cases passed\n", run - fails, run);
	return fails ? 1 : 0;
}
