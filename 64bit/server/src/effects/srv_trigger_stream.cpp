// srv_trigger_stream.cpp - the trigger stream as one object for a host (ticket 4722; srv_trigger_stream.h).
// Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_trigger_stream.h"
#include "srv_model_divert.h"     // 4791 (5376: its own header)
#include "srv_particle_scene.h"   // 4790

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cwctype>

#include "c5r/effects/projectile_model.h"   // 4728: loadInstallEffects
#include "c5r/units/placement.h"
#include "vp_walk_effects.h"   // 0795: the prop route's count for its line

#include <cmath>
#include <set>
#include <tuple>

namespace srveffects {

namespace {

void findScripts(const std::wstring& dir, std::vector<std::wstring>& out)
{
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if(h == INVALID_HANDLE_VALUE)
		return;
	do
	{
		const std::wstring n = fd.cFileName;
		if(n == L"." || n == L"..")
			continue;
		const std::wstring p = dir + L"\\" + n;
		if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			findScripts(p, out);
		else if(n.size() > 13)
		{
			std::wstring tail = n.substr(n.size() - 13);
			for(wchar_t& c : tail)
				c = (wchar_t)std::towlower(c);
			if(tail == L"3dscripts.xml")
				out.push_back(p);
		}
	} while(FindNextFileW(h, &fd));
	FindClose(h);
}

bool readFile(const std::wstring& p, std::string& out)
{
	FILE* f = _wfopen(p.c_str(), L"rb");
	if(!f)
		return false;
	char buf[65536];
	size_t n;
	out.clear();
	while((n = fread(buf, 1, sizeof buf, f)) > 0)
		out.append(buf, n);
	fclose(f);
	return true;
}

}  // namespace

size_t loadScriptTable(const std::wstring& install, c5m::TableSource* db, ScriptTable& out, const std::atomic<bool>* cancel)
{
	std::vector<std::wstring> files;
	if(!install.empty())
		findScripts(install + L"\\Assets", files);
	std::stable_sort(files.begin(), files.end(), [](const std::wstring& a, const std::wstring& b) {
		const bool sa = a.find(L"\\Assets\\Sounds\\") != std::wstring::npos, sb = b.find(L"\\Assets\\Sounds\\") != std::wstring::npos;
		return sa != sb ? sa : a < b;
	});
	size_t rows = 0;
	for(const std::wstring& p : files)
	{
		if(cancel && *cancel)
			return rows;
		std::string text;
		if(readFile(p, text))
			rows += out.loadXml(text);
	}
	if(db)
	{
		std::vector<c5m::DbRow> r;
		c5m::Error e;
		if(db->rows("Audio_3DSounds", {"ScriptID", "Looping"}, r, &e))
			for(auto& row : r)
				if(!row[0].null && !row[0].text.empty())
				{
					std::string l = row[1].null ? std::string() : row[1].text;
					for(char& ch : l)
						ch = (char)std::tolower((unsigned char)ch);
					out.set(row[0].text, l == "1" || l == "true");
					++rows;
				}
	}
	return rows;
}

bool loadPlotTags(c5m::TableSource& db, PlotTags& out, std::string& why)
{
	why.clear();
	for(int k = 0; k < 2; ++k)
	{
		const char* table = k ? "Features" : "Terrains";
		std::vector<c5m::DbRow> rows;
		c5m::Error e;
		if(!db.rows(table, {"ID", "EffectTypeTag"}, rows, &e))
		{
			why = std::string(table) + ": " + e.what;
			return false;
		}
		std::map<int32_t, std::string>& m = k ? out.feature : out.terrain;
		for(auto& r : rows)
			if(!r[0].null)
				m[(int32_t)std::atoi(r[0].text.c_str())] = r[1].null ? std::string() : r[1].text;
	}
	return true;
}

// $(WEAPON) from the member's Index-0 weapon row (unit-combat-server.md 11.3), the figure's member from the controller;
// 5052 (W, strikerWeapon): a unit that does not strike in its running fight takes its opponent's figure 0 instead;
// 5055 (strikerMelee): for a Sound every unit struck in its running fight does, and its own is the emitter's second try.
// 5058 (cityEra): a Sound whose striker is a city takes the city's weapon by its owner's era (CityWeaponTag), its own the
// second try; an unknown era keeps its own as before.
// $(TERRAIN) from the host, else DIRT (counted).
class TriggerStream::Subs : public Substitutions
{
public:
	struct Weapon
	{
		std::string tag, sound;
	};
	std::map<std::string, Weapon> weapons;
	c5r::unitanim::CombatArtTables tables;
	const c5r::unitanim::Controller* ctl = nullptr;
	std::map<std::pair<int32_t, int32_t>, c5r::unitanim::CombatUnitFigures> cache;   // this frame's
	UnitTerrainFn* terrainFn = nullptr;
	uint64_t standIn = 0;
	bool strikerWeapon = false;   // 5052 (W)
	bool strikerMelee = false;    // 5055 (with strikerWeapon)
	bool cityEra = false;         // 5058 (with strikerWeapon)
	bool plotTerrain = false;     // 5052 (T): only for the counters (the host's function does the lookup)
	FightWeaponRoles roles;       // 5052 (W): the running fights (fightArt adds, the fights' OwnerEnds remove)
	NameCounters n;
	bool terrain(int32_t player, int32_t unit, std::string& out) override
	{
		if(terrainFn && *terrainFn && (*terrainFn)(player, unit, out) && !out.empty())
			return true;
		++standIn;
		if(plotTerrain)
			++n.plotNoTable;
		out = "DIRT";
		return true;
	}
	const c5r::unitanim::CombatUnitFigures* figuresOf(int32_t player, int32_t unit)
	{
		if(!ctl)
			return nullptr;
		const auto key = std::make_pair(player, unit);
		auto it = cache.find(key);
		if(it == cache.end())
		{
			c5r::unitanim::CombatUnitFigures f;
			if(!ctl->combatFigures(player, unit, tables, f).ok())
				return nullptr;
			it = cache.emplace(key, std::move(f)).first;
		}
		return &it->second;
	}
	bool isAir(int32_t p, int32_t u)
	{
		const c5r::unitanim::CombatUnitFigures* f = figuresOf(p, u);
		if(f)
			for(const c5r::unitanim::CombatMemberArt& m : f->members)
				if(m.domain == "Air")
					return true;
		return false;
	}
	// The figure's member's weapon row: the sound tag for a Sound (else the weapon tag), the weapon tag for an Effect.
	// 0: no such figure; -1: its member has no weapon row; 1: out set.
	int memberWeapon(const c5r::unitanim::CombatUnitFigures& src, int32_t figure, TrigType type, std::string& out) const
	{
		int32_t at = 0;
		for(const c5r::unitanim::CombatMemberArt& m : src.members)
		{
			if(figure >= at && figure < at + m.count)
			{
				auto w = weapons.find(m.member);
				if(w == weapons.end())
					return -1;
				out = type == TrigType::Sound && !w->second.sound.empty() ? w->second.sound : w->second.tag;
				return 1;
			}
			at += m.count;
		}
		return 0;
	}
	bool weapon(int32_t player, int32_t unit, int32_t figure, TrigType type, int32_t ec, std::string& out) override
	{
		(void)ec;
		const c5r::unitanim::CombatUnitFigures* src = figuresOf(player, unit);
		if(!src)
			return false;
		bool fromOpponent = false;
		if(strikerWeapon && roles.size())   // 5052 (W)
		{
			auto air = [this](int32_t p, int32_t u) { return isAir(p, u); };
			int32_t op = -1, ou = -1, era = -1;
			switch(roles.namer(player, unit, air, op, ou, strikerMelee && type == TrigType::Sound, &era))   // 5055: struck
			{
			case FightWeaponRoles::Namer::Opponent:
				if(const c5r::unitanim::CombatUnitFigures* of = figuresOf(op, ou))
				{
					src = of;
					figure = 0;   // stock: the other participant's figure 0
					fromOpponent = true;
				}
				break;
			case FightWeaponRoles::Namer::OpponentCity:
				if(cityEra && type == TrigType::Sound && era >= 0)   // 5058: the striking city's weapon by its owner's era
				{
					out = CityWeaponTag(era);
					++n.strikerCityEra;
					return true;
				}
				++n.strikerCity;   // a city has no figure: the unit's own, as before
				break;
			default:
				break;
			}
		}
		const int r = memberWeapon(*src, figure, type, out);
		if(r < 0 && fromOpponent)
			++n.strikerNoWeapon;
		if(r > 0 && fromOpponent)
			++n.strikerNamed;
		return r > 0;
	}
	// 5055: the figure's own weapon when weapon() gave its striker's for this Sound (strikerMelee only: 5052's rule has no
	// second try)
	bool weaponFallback(int32_t player, int32_t unit, int32_t figure, TrigType type, int32_t ec, std::string& out) override
	{
		(void)ec;
		if(!strikerWeapon || (!strikerMelee && !cityEra) || type != TrigType::Sound || !roles.size())
			return false;
		auto air = [this](int32_t p, int32_t u) { return isAir(p, u); };
		int32_t op = -1, ou = -1, era = -1;
		const FightWeaponRoles::Namer nm = roles.namer(player, unit, air, op, ou, strikerMelee, &era);
		const bool striker = strikerMelee && nm == FightWeaponRoles::Namer::Opponent && figuresOf(op, ou);
		const bool city = cityEra && nm == FightWeaponRoles::Namer::OpponentCity && era >= 0;   // 5058
		if(!striker && !city)
			return false;
		const c5r::unitanim::CombatUnitFigures* src = figuresOf(player, unit);
		if(!src || memberWeapon(*src, figure, type, out) <= 0)
			return false;
		++n.strikerFallback;
		return true;
	}
};

TriggerStream::TriggerStream() {}
TriggerStream::~TriggerStream()
{
	std::string why;
	close(why);
}

// ---- ticket 5801: what open() reads, read beforehand ----
bool RowsKept::rows(const std::string& table, const std::vector<std::string>& columns, std::vector<c5m::DbRow>& out, c5m::Error* err)
{
	std::string key = table;
	for(const std::string& c : columns)
		key += '\n' + c;
	auto it = kept_.find(key);
	if(it == kept_.end())
	{
		if(!keep_)
		{
			++missed_;
			if(else_)
				return else_->rows(table, columns, out, err);
			if(err)
				err->what = "table " + table + " was not read beforehand";
			return false;
		}
		Answer a;
		a.ok = keep_->rows(table, columns, a.rows, &a.err);
		it = kept_.emplace(key, std::move(a)).first;
	}
	out = it->second.rows;
	if(!it->second.ok && err)
		*err = it->second.err;
	return it->second.ok;
}

namespace {

const char* const kNoScripts = "no 3D script under the install's Assets nor in Audio_3DSounds: no loop flag known";

// ArtDefine_UnitMemberCombatWeapons as open() asks for it
bool weaponRows(c5m::TableSource& db, std::vector<c5m::DbRow>& rows, c5m::Error& e)
{
	return db.rows("ArtDefine_UnitMemberCombatWeapons", {"UnitMemberType", "Index", "WeaponTypeTag", "WeaponTypeSoundOverrideTag"}, rows, &e);
}

// The install's files for a read that may be cancelled: from then on it holds none, so the library's load ends at once
class CancellableFiles : public c5m::FileProvider
{
public:
	CancellableFiles(c5m::FileProvider& f, const std::atomic<bool>* c) : f_(f), c_(c) {}
	bool read(const std::string& n, c5m::Bytes& out, std::string* origin) override { return !(c_ && *c_) && f_.read(n, out, origin); }
	bool exists(const std::string& n, std::string* origin) override { return !(c_ && *c_) && f_.exists(n, origin); }

private:
	c5m::FileProvider& f_;
	const std::atomic<bool>* c_;
};

double msNow()
{
	LARGE_INTEGER t, f;
	QueryPerformanceCounter(&t);
	QueryPerformanceFrequency(&f);
	return 1000.0 * (double)t.QuadPart / (double)f.QuadPart;
}

}  // namespace

bool readTriggerStreamData(const TriggerStreamConfig& cfg, c5m::TableSource& db, const std::atomic<bool>* cancel, TriggerStreamData& out,
                           std::string& why)
{
	auto stop = [&]() {
		if(!cancel || !*cancel)
			return false;
		why = "cancelled";
		return true;
	};
	why.clear();
	const double t0 = msNow();
	// the tables first, as open() asks for them: what each reader makes of its rows is thrown away here, its rows stay
	out.rows.keepFrom(&db);
	{
		std::vector<c5m::DbRow> r;
		c5m::Error e;
		std::string w;
		PlotTags tags;
		c5r::unitanim::CombatArtTables tables;
		FightGeometry geo;
		weaponRows(out.rows, r, e);
		if(cfg.plotTerrain)
			loadPlotTags(out.rows, tags, w);
		c5r::unitanim::loadCombatTables(out.rows, tables, w);
		geo.open(out.rows, w);
	}
	const double t1 = msNow();
	out.rowsMs = t1 - t0;
	if(stop())
		return false;
	std::shared_ptr<ScriptTable> scripts = std::make_shared<ScriptTable>();
	loadScriptTable(cfg.install, &out.rows, *scripts, cancel);
	out.rows.keepFrom(nullptr);
	out.scripts = scripts;
	const double t2 = msNow();
	out.scriptsMs = t2 - t1;
	if(stop())
		return false;
	if(scripts->empty())
	{
		why = kNoScripts;
		return false;
	}
	if(cfg.effects && cfg.files && cfg.provider)
	{
		std::shared_ptr<c5m::EffectLibrary> lib = std::make_shared<c5m::EffectLibrary>();
		CancellableFiles files(*cfg.provider, cancel);
		if(c5r::effects::loadInstallEffects(*cfg.files, files, *lib, out.effectsWhy))
			out.effects = lib;
		else if(out.effectsWhy.empty())
			out.effectsWhy = "not read";
	}
	out.effectsMs = msNow() - t2;
	return !stop();
}

bool TriggerStream::open(const TriggerStreamConfig& cfg, c5m::TableSource& dbOpen, std::string& why, TriggerStreamData* data)
{
	if(data)
		data->rows.elseFrom(&dbOpen);
	c5m::TableSource& db = data ? static_cast<c5m::TableSource&>(data->rows) : dbOpen;   // ticket 5801
	why.clear();
	if(em_)
	{
		why = "the trigger stream is already open";
		return false;
	}
	if(data)
		scripts_ = data->scripts;
	else
	{
		std::shared_ptr<ScriptTable> scripts = std::make_shared<ScriptTable>();
		loadScriptTable(cfg.install, &db, *scripts);
		scripts_ = scripts;
	}
	if(!scripts_ || scripts_->empty())
	{
		why = kNoScripts;
		return false;
	}
	subs_.reset(new Subs());
	cfg_ = cfg;   // 5052
	subs_->strikerWeapon = cfg.strikerWeapon;
	subs_->strikerMelee = cfg.strikerWeapon && cfg.strikerMelee;   // 5055
	subs_->cityEra = cfg.strikerWeapon && cfg.cityEra;             // 5058
	subs_->plotTerrain = cfg.plotTerrain;
	plotTags_ = PlotTags();
	plotTagsWhy_.clear();
	if(cfg.plotTerrain && !loadPlotTags(db, plotTags_, plotTagsWhy_))
		plotTags_ = PlotTags();   // every plot DIRT (counted plotDirt); the host says plotTagsWhy() LOUD
	{
		std::vector<c5m::DbRow> rows;
		c5m::Error e;
		if(!weaponRows(db, rows, e))
		{
			why = "ArtDefine_UnitMemberCombatWeapons: " + e.what;
			return false;
		}
		for(auto& r : rows)
			if(!r[0].null && !r[1].null && r[1].text == "0")
				subs_->weapons[r[0].text] = Subs::Weapon{r[2].null ? "" : r[2].text, r[3].null ? "" : r[3].text};
	}
	if(!c5r::unitanim::loadCombatTables(db, subs_->tables, why))
		return false;
	subs_->terrainFn = &terrain_;
	// 4728: the positions are the fight geometry's (a fighting figure's pose and bones; else the unit's root as before)
	geo_.reset(new FightGeometry());
	effectsWhy_.clear();
	bool effects = cfg.effects;
	// ticket 5801: in place before the particle scenes take a reference to it; read here below where none was given
	std::shared_ptr<c5m::EffectLibrary> ownFx;
	if(data && data->effects)
		fxlib_ = data->effects;
	else
		fxlib_ = ownFx = std::make_shared<c5m::EffectLibrary>();
	{
		std::string gw;
		if(!geo_->open(db, gw))
		{
			effectsWhy_ = "the fight geometry's tables: " + gw;   // positions still served; no routes (no flight planner)
			effects = false;
		}
	}
	geo_->setUnitRoot([this](int32_t player, int32_t unit, float out[3]) { return root_ && root_(player, unit, out); });
	geo_->setSubstitutions(subs_.get());
	geo_->setGrid(grid_);
	geo_->setProjectilePose(cfg.routes.projectilePose);   // 5064
	geo_->setProjectileChildScale(cfg.routes.projectileChildScale);   // 5095
	TriggerSink* sink = nullptr;
	if(!cfg.section.empty())
	{
		sec_.reset(new SectionSink());
		if(!sec_->open(cfg.section, why))
		{
			sec_.reset();
			return false;
		}
		sec_->setRequireRouteS(cfg.requireRouteS);   // ticket 4783: R9, the question asked now
		sink = sec_.get();
	}
	// 4790: the particle scene the particle divert feeds (needs the install's files; the library is read below)
	particlesWhy_.clear();
	const bool particles = cfg.particles && cfg.provider;
	if(cfg.particles && !cfg.provider)
		particlesWhy_ = "no install files given to the trigger stream";
	if(particles)
	{
		pscene_.reset(new SrvParticleScene(*cfg.provider, *fxlib_, true));   // 5424: 4794's TEST ONLY switches, this scene only
		// 5422 (effects-server.md 5.30): stock's curve age and first-frame burst update, for render_particles=1 only
		c5r::effects::SimOptions so;
		so.curveBeforeStep = true;
		so.burstBirthUpdate = true;
		pscene_->setSimOptions(so);
	}
	// 4790: the particle divert in front of whatever the section's side starts with (4791's divert or the section)
	auto front = [this, particles](TriggerSink& s, const SectionSink* sec, bool observe) -> TriggerSink& {
		if(!particles)
			return s;
		pdivert_.reset(new ParticleDivert(s, sec, observe, *pscene_));
		return *pdivert_;
	};
	if(!cfg.logPath.empty())
	{
		log_.reset(new LogSink());
		if(!log_->open(cfg.logPath, why))
		{
			log_.reset();
			return false;
		}
		if(sink)
		{
			if(cfg.modelEffects)   // 4791: the diverter in front of the section only; the log keeps every record
			{
				divert_.reset(new ModelDivert(*sec_, sec_.get(), false));
				tee_.reset(new TeeSink(front(*divert_, sec_.get(), false), *log_));
			}
			else
				tee_.reset(new TeeSink(front(*sec_, sec_.get(), false), *log_));
			sink = tee_.get();
		}
		else
		{
			sink = log_.get();
			if(cfg.modelEffects)   // 4791: no section (offline): observe, every record goes on to the log
			{
				divert_.reset(new ModelDivert(*log_, nullptr, true));
				sink = divert_.get();
			}
			sink = &front(*sink, nullptr, true);   // 4790: offline: observe as well
		}
	}
	else if(sink && cfg.modelEffects)   // 4791: a section without a log
	{
		divert_.reset(new ModelDivert(*sec_, sec_.get(), false));
		sink = &front(*divert_, sec_.get(), false);
	}
	else if(sink)   // 4790: a section without a log, no model divert
		sink = &front(*sec_, sec_.get(), false);
	if(!sink)
	{
		why = "neither a section nor a log";
		return false;
	}
	// 5378: lasting trigger effects live by their trigger only while the server draws the particles (render_particles=1,
	// TEST ONLY), where the early ClipEnded stops cut the trails; the shipped path keeps main's rule (effects-server.md 5.17)
	EmitterParams ep = cfg.params;
	ep.effectsByTrigger = ep.effectsByTrigger || particles;
	em_.reset(new TriggerEmitter(*sink, ep));
	em_->setScripts(scripts_.get());
	em_->setSubstitutions(subs_.get());
	em_->setPositions(geo_.get());
	tap_.reset(new AnimTriggerTap(*em_));
	Subs* subs = subs_.get();
	FightGeometry* geo = geo_.get();
	tap_->beforeFrame = [subs, geo](const c5r::unitanim::Controller& c) {
		subs->ctl = &c;
		subs->cache.clear();
		geo->beginFrame(c);   // 4728: this frame's pose programs
	};
	// 4728: the fights' art, speeds, targets and poses; the ends drop them
	tap_->onFightArt = [this](const srvunits::Fight& f, c5r::unitanim::Controller& c, c5r::unitanim::ArtSource& art,
	                          c5r::unitanim::CombatArtTables& tables) { fightArt(f, c, art, tables); };
	tap_->onFightRun = [geo](uint32_t seq, const c5r::unitanim::CombatResult& r,
	                         const std::shared_ptr<const c5r::unitanim::FightMotion>& m, double elapsed) { geo->fightRun(seq, r, m, elapsed); };
	tap_->afterFrame = [geo, subs](const std::vector<srvunits::OwnerEnd>& ends) {
		geo->ownerEnds(ends);
		for(const srvunits::OwnerEnd& e : ends)   // 5052 (W): the fight's own end drops its roles (after its records)
			if(e.why != srvunits::FightEnd::ClipEnded)
				subs->roles.ended(e.seq);
	};
	if(effects && (!cfg.files || !cfg.provider))
	{
		effectsWhy_ = "no install files given to the trigger stream";
		effects = false;
	}
	if(effects)
	{
		std::string ew;
		if(data && !data->effects)
			ew = data->effectsWhy;
		if(ownFx && (data || !c5r::effects::loadInstallEffects(*cfg.files, *cfg.provider, *ownFx, ew)))
			effectsWhy_ = "the install's effect definitions: " + ew;
		else
		{
			names_.reset(new c5r::effects::EffectNames(*fxlib_));
			geo_->setNames(names_.get());
			if(ep.effectsByTrigger)   // 5378: each effect's hold after its last post is its definition's own duration
			{
				std::map<std::string, double> holds;
				for(const std::string& n : fxlib_->names(c5m::FxKind::VisEffect))
					if(const c5m::VisEffectDef* v = fxlib_->vis_effect(n))
						holds[n] = c5m::EffectLibrary::duration(*v, -1.0f);
				em_->setEffectHolds(&holds);
			}
			if(cfg.bones)
				geo_->setBoneSource(cfg.provider, cfg.strings);
			routes_.reset(new EffectRoutes(*em_, *names_, cfg.routes));
			routes_->setSubstitutions(subs_.get());
			routes_->setPositions(geo_.get());
			routes_->setScripts(scripts_.get());
			auto files = [this](const std::string& file) -> const c5m::TriggerSystem* {
				const c5m::TriggerSystem* ts = nullptr;
				return ctl_ && ctl_->logic() && ctl_->logic()->triggers(file, ts).ok() ? ts : nullptr;
			};
			routes_->setTriggerFiles(files);
			geo_->setTriggerFiles(files);
			EffectRoutes* routes = routes_.get();
			routes_->setFlightPlanner([geo, routes](const TriggerIn& t, const std::string& effect, const float from[3],
			                                        c5r::effects::ProjectileSpec& out, std::string& why) {
				return geo->plan(t, effect, from, routes->now(), out, why);
			});
			tap_->setRoutes(routes_.get());
		}
	}
	// 4791: the model-only VisEffects the diverter takes (their duration: fBaseDuration x fBaseDurationScale)
	modelEffectsWhy_.clear();
	if(divert_)
	{
		if(!routes_ || !cfg.provider)
			modelEffectsWhy_ = "the effect routes did not open: " + effectsWhy_;
		else
		{
			std::map<std::string, float> d;
			for(const std::string& n : c5r::effects::modelOnlyEffects(*fxlib_, *cfg.provider))
				if(const c5m::VisEffectDef* v = fxlib_->vis_effect(n))
					d[n] = (std::max)(0.0f, v->base_duration * v->base_duration_scale);
			if(d.empty())
				modelEffectsWhy_ = "no model-only VisEffect in the install's effect definitions";
			divert_->setEffects(std::move(d));
		}
	}
	// 4790: the particle-only VisEffects the particle divert takes; the mixed ones it only counts (stage A)
	if(pdivert_)
	{
		if(!routes_)
			particlesWhy_ = "the effect routes did not open: " + effectsWhy_;
		else
		{
			std::vector<std::string> mixed;
			std::map<std::string, float> d = c5r::effects::particleOnlyEffects(*fxlib_, *cfg.provider, &mixed);
			if(d.empty())
				particlesWhy_ = "no particle-only VisEffect in the install's effect definitions";
			pdivert_->setEffects(std::move(d));
			pdivert_->setMixed(mixed);
		}
	}
	openExtraParticles(cfg.extraParticleEffect);   // 4989
	// 0795: the prop route (its bones need the install's files; its trigger files are the controller's)
	propsWhy_.clear();
	if(cfg.props)
	{
		if(!cfg.provider)
			propsWhy_ = "no install files given to the trigger stream (no bones)";
		else
		{
			propPoser_.reset(new c5r::effects::BonePoser(*cfg.provider, cfg.strings));
			propBones_.reset(new PoserBones(*propPoser_));
			props_.reset(new WalkEffects(*em_, cfg.propParams));
			props_->setBones(propBones_.get());
			props_->setTriggerFiles([this](const std::string& file) -> const c5m::TriggerSystem* {
				const c5m::TriggerSystem* ts = nullptr;
				return ctl_ && ctl_->logic() && ctl_->logic()->triggers(file, ts).ok() ? ts : nullptr;
			});
			if(sec_ && sec_->section())
				VPTrigSetProps(sec_->section(), true);   // the shell drops the EXE's copy only while this is the generation's
		}
	}
	return true;
}

void TriggerStream::propsFrame(const c5r::units::FramePlan* plans, const bool* planOk, size_t copies,
                               const c5r::unitanim::Controller& c, const std::map<int64_t, srvunits::UnitXform>& xforms,
                               double nowMs, std::vector<std::string>& lines)
{
	if(!props_)
		return;
	ctl_ = const_cast<c5r::unitanim::Controller*>(&c);   // the trigger files' cache (LogicCache::triggers caches; one thread)
	const double dt = propsClock_.take(nowMs);
	// R9: the records only while route S is TAKEN (a dropped start is retried, but posing every frame for nothing is not)
	const bool taken = !sec_ || !sec_->requireRouteS() || sec_->routeSTaken() == VPTRIG_TAKEN_YES;
	if(!taken)
	{
		if(propsTaken_ && props_->live())
			props_->stopAll();
		propsTaken_ = false;
		return;
	}
	if(!propsTaken_)
		lines.push_back("units: props (0795): the server draws the units' model-effect props (" + std::to_string(VP_WALK_EFFECT_COUNT) +
		                " names, render_units_props=1)");
	propsTaken_ = true;
	std::map<std::tuple<int32_t, int32_t, uint32_t>, const c5r::unitanim::FigureProgram*> progs;
	for(const c5r::unitanim::FigureProgram& p : c.programs())
		progs[std::make_tuple(p.player, p.id, p.figure)] = &p;
	propFigs_.clear();
	std::set<int64_t> done;
	const size_t order[3] = {1, 0, 2};   // copy 0 first: a unit's placement is the same in every copy (the pass moves it)
	for(size_t oi = 0; oi < 3; ++oi)
	{
		const size_t ci = order[oi];
		if(ci >= copies || (planOk && !planOk[ci]))
			continue;
		for(const c5r::units::UnitPlan& up : plans[ci].units)
		{
			if(!up.status.ok() || !up.art || up.placement.placed.empty())
				continue;
			const int64_t key = srvunits::UnitKeyOf(up.player, up.id);
			if(!done.insert(key).second)
				continue;
			// the unit extras' turn, scale and lift (ApplyUnitXforms' pivot: the root, z the mean of the figures' z)
			const srvunits::UnitXform* x = nullptr;
			auto xi = xforms.find(key);
			if(xi != xforms.end())
				x = &xi->second;
			float pivot[3] = {up.placement.rootX, up.placement.rootY, 0};
			if(x)
			{
				double zs = 0;
				for(const c5r::units::FigurePlacement& f : up.placement.placed)
					zs += f.z;
				pivot[2] = (float)(zs / (double)up.placement.placed.size());
			}
			for(const c5r::units::FigurePlacement& fp : up.placement.placed)
			{
				auto pi = progs.find(std::make_tuple(up.player, up.id, (uint32_t)fp.figure));
				if(pi == progs.end() || pi->second->member >= up.art->members.size())
					continue;
				const c5r::units::MemberArt& m = up.art->members[pi->second->member];
				PropFigure f;
				f.player = up.player;
				f.unit = up.id;
				f.figure = fp.figure;
				f.member = &m;
				f.program = &pi->second->program;
				f.frame.x = fp.x;
				f.frame.y = fp.y;
				f.frame.z = fp.z;
				f.frame.yaw = fp.yaw;
				f.frame.scale = std::isfinite(m.scale) && m.scale > 0 ? m.scale : 1.0f;
				if(x)
					foldXform(f.frame, pivot, x->heading ? x->yaw - up.placement.yaw : 0.0f, x->scale, x->lift);
				propFigs_.push_back(f);
			}
		}
	}
	props_->frame(propFigs_, dt);
	for(std::string& l : props_->takeLines())
		lines.push_back(l);
	if(props_->live() && (propsLineMs_ < 0 || nowMs - propsLineMs_ >= 30000.0))
	{
		propsLineMs_ = nowMs;
		const PropCounters& k = props_->counters();
		char b[400];
		snprintf(b, sizeof(b),
		         "units props (0795): live %zu (max %zu), starts %llu, moves %llu, keep-alive %llu, stops %llu (gone %llu), "
		         "refused start %llu move %llu stop %llu, no bone %llu, full %llu, deferred %llu, fight clips %llu",
		         k.live, k.liveMax, (unsigned long long)k.starts, (unsigned long long)k.moves, (unsigned long long)k.keepAlives,
		         (unsigned long long)k.stops, (unsigned long long)k.stopsGone, (unsigned long long)k.startRefused,
		         (unsigned long long)k.moveRefused, (unsigned long long)k.stopRefused, (unsigned long long)k.noBone,
		         (unsigned long long)k.full, (unsigned long long)k.deferred, (unsigned long long)k.fightTaken);
		lines.push_back(b);
	}
}

void TriggerStream::pollRouteS(std::vector<std::string>& lines)
{
	if(!sec_)
		return;
	sec_->pollRouteS();
	std::string line;
	while(sec_->takeLine(line))
		lines.push_back(line);
}

void TriggerStream::fightTime(double step)
{
	if(sec_)
		sec_->fightTime(step);
}

void TriggerStream::standTime(double ms)
{
	if(sec_)
		sec_->standTime(ms);
}

void TriggerStream::unseenFrame(int64_t frameId)
{
	if(sec_)
		sec_->unseenFrame(frameId);
}

void TriggerStream::takeGivenUp(std::vector<uint32_t>& ids, std::vector<std::string>& lines)
{
	if(!sec_)
		return;
	sec_->takeGivenUp(ids);
	std::string line;
	while(sec_->takeLine(line))
		lines.push_back(line);
}

size_t TriggerStream::fightArt(const srvunits::Fight& f, c5r::unitanim::Controller& c, c5r::unitanim::ArtSource& art,
                               c5r::unitanim::CombatArtTables& tables)
{
	ctl_ = &c;
	if(subs_ && cfg_.strikerWeapon)   // 5052 (W): who strikes in this fight
	{
		FightWeaponRoles::Fight r;
		r.seq = f.seq;
		r.attPlayer = f.attacker.owner;
		r.attUnit = f.attacker.city >= 0 ? -1 : f.attacker.unit;
		r.attCity = f.attacker.city;
		r.defPlayer = f.defender.owner;
		r.defUnit = f.defender.city >= 0 ? -1 : f.defender.unit;
		r.retaliates = (f.rec.flags & SrvFeed::kCombatDefenderRetaliates) != 0;
		r.attackerDamage = SrvFeed::CombatDamage(f.rec, 0);
		if(subs_->cityEra)   // 5058: a city side's owner era from its player record (-1: no core or no record)
		{
			r.attCityEra = f.attacker.city >= 0 ? ownerEra(f.attacker.owner) : -1;
			r.defCityEra = f.defender.city >= 0 ? ownerEra(f.defender.owner) : -1;
		}
		subs_->roles.started(r);
	}
	if(!geo_)
		return 0;
	if(core_)
		geo_->setWidth(core_->width());   // the map's width of this load
	geo_->fightStarted(f);
	std::map<std::string, const c5m::TriggerSystem*> todo;
	for(const srvunits::FightSide* s : {&f.attacker, &f.defender})
	{
		if(s->unit < 0)
			continue;
		const c5r::units::UnitInput* u = c.unitInput(s->owner, s->unit);
		if(!u)
			continue;
		c5r::units::PlayerInput pin;
		const c5r::units::PlayerInput* owner = nullptr;
		if(core_)
		{
			const srvunits::PlayerArt pa = core_->playerArt(s->owner);
			if(pa.have && pa.artOk)
			{
				pin = pa.in;
				owner = &pin;
			}
		}
		std::shared_ptr<c5r::units::UnitArt> ua(new c5r::units::UnitArt());
		if(!art.resolve(*u, owner, *ua).ok())
		{
			++geo_->counters().artFails;
			continue;
		}
		geo_->unitArt(s->owner, s->unit, ua);
		if(!names_)
			continue;
		for(const c5r::units::MemberArt& m : ua->members)
		{
			if(!speedDone_.insert(m.member).second)
				continue;
			// the first of the member's trigger files that hands an effect over (a Transfer row): applyEffectSpeeds
			for(const c5m::ResolvedTrigger& rt : m.files.timed_triggers)
			{
				const c5m::TriggerSystem* ts = nullptr;
				if(!c.logic() || !c.logic()->triggers(c5m::basename_lower(rt.file.name), ts).ok() || !ts)
					continue;
				bool transfer = false;
				for(const c5m::FtsTrigger& t : ts->triggers)
					transfer = transfer || t.type == c5m::TriggerType::Transfer;
				if(transfer)
				{
					todo[m.member] = ts;
					break;
				}
			}
		}
	}
	if(todo.empty() || !names_)
		return 0;
	const size_t n = c5r::effects::applyEffectSpeeds(tables, todo, *names_);
	geo_->counters().speedMembers += todo.size();
	geo_->counters().speedWeapons += n;
	return n;
}

bool TriggerStream::close(std::string& why)
{
	why.clear();
	bool ok = true;
	if(sec_)
		sec_->stop();
	if(log_ && log_->isOpen())
		ok = log_->close(why);
	return ok;
}

int32_t TriggerStream::ownerEra(int32_t owner) const
{
	if(!core_ || owner < 0)
		return -1;
	const std::vector<SrvFeed::PlayerRecord>& ps = core_->players();
	if((size_t)owner >= ps.size() || ps[owner].player != owner || ps[owner].era < 0)
		return -1;
	return ps[owner].era;
}

void TriggerStream::useCore(const srvunits::UnitsCore* core)
{
	core_ = core;   // 4728: the owners' art inputs, the map's width
	if(geo_ && core)
		geo_->setWidth(core->width());
	const c5r::heightfield::HeightGrid* const* grid = &grid_;
	root_ = [core, grid](int32_t player, int32_t unit, float out[3]) {
		if(!core)
			return false;
		if(core->rootOf(player, unit, out[0], out[1], out[2]))
			return true;   // mode exe: the newest position
		SrvFeed::UnitRecord r;
		if(!*grid || !core->record(player, unit, r) || r.plot < 0 || core->width() == 0)
			return false;
		const int32_t x = r.plot % (int32_t)core->width(), y = r.plot / (int32_t)core->width();
		if(!c5r::units::plotCentre(**grid, x, y, out[0], out[1]).ok())
			return false;
		out[2] = 0;   // the plot's height is not sampled [I]: 3D audio's distance from the camera dominates
		return true;
	};
}

uint64_t TriggerStream::terrainStandIn() const
{
	return subs_ ? subs_->standIn : 0;
}

bool TriggerStream::plotTag(int32_t terrainId, int32_t featureId, std::string& out)
{
	const PlotTags::From from = plotTags_.tagOf(terrainId, featureId, out);
	if(subs_)
	{
		NameCounters& n = subs_->n;
		++(from == PlotTags::From::Feature ? n.plotFeature : from == PlotTags::From::Terrain ? n.plotTerrain : n.plotDirt);
	}
	return true;
}

NameCounters TriggerStream::nameCounters() const
{
	return subs_ ? subs_->n : NameCounters();
}

// Ticket 4791
const c5r::effects::ModelEffectSet* TriggerStream::modelEffects() const
{
	return divert_ && divert_->any() ? &divert_->set : nullptr;
}

uint64_t TriggerStream::modelEffectsDiverted() const
{
	return divert_ ? divert_->diverted : 0;
}

void TriggerStream::modelEffectsFrame(double nowMs)
{
	if(!divert_)
		return;
	const double dt = modelClock_.take(nowMs);
	divert_->set.tick((float)dt);
	divert_->watchdog();
}

// Ticket 4790 stage 2
SrvParticleScene* TriggerStream::particles()
{
	return pdivert_ && pdivert_->any() ? pscene_.get() : nullptr;
}

ParticleDivertCounters TriggerStream::particleDivertCounters() const
{
	return pdivert_ ? pdivert_->counters() : ParticleDivertCounters();
}

void TriggerStream::setParticleFog(const uint8_t* states, size_t n, uint32_t mapW, uint32_t mapH)
{
	pfog_ = states;
	pfogN_ = n;
	pfogW_ = mapW;
	pfogH_ = mapH;
	if(pdivert_)
		particleFogToDivert();
}

void TriggerStream::particleFogToDivert()
{
	pdivert_->setFog(grid_, pfog_, pfogN_, pfogW_, pfogH_, grid_ ? grid_->wrapX : true);
}

void TriggerStream::particlesFrame(double nowMs, std::vector<std::string>* lines)
{
	if(!pdivert_ || !pscene_)
		return;
	const double dt = particleClock_.take(nowMs);
	pscene_->tick((float)dt);
	pdivert_->watchdog((float)dt);
	if(!lines || (particleLineMs_ >= 0 && nowMs - particleLineMs_ < 10000.0))   // stage 4: the counters line
		return;
	const ParticleDivertCounters& d = pdivert_->counters();
	const ParticleSceneCounters& k = pscene_->counters();
	// the set's own counters (W284, after the first live look drew nothing with 50 starts: which step lost them)
	const c5r::effects::ParticleSetCounters& e = pscene_->set().counters();
	const size_t liveN = pscene_->set().instances().size();
	const uint64_t sum = d.diverted + d.moved + d.stopped + d.ownerStops + d.capped + d.notTaken + d.mixedStageA +
	                     k.starts + k.notParticleOnly + k.artFailed + k.draws + k.quads + k.noTexture + k.noProgram +
	                     k.blendUnknown + k.drawFailed + k.builderNotDrawn + k.restDropped + k.facesEmitter + k.auxMissing +
	                     e.started + e.extended + e.dropped + e.unknown + e.notMade + e.noArt + e.emitterRefused +
	                     e.stopsDeferred + liveN;
	if(sum == particleLineSum_)
		return;
	particleLineSum_ = sum;
	particleLineMs_ = nowMs;
	char b[960];
	snprintf(b, sizeof(b),
	         "units particles (4790): diverted %llu, moved %llu, stopped %llu, owner stops %llu, capped %llu, not taken %llu, "
	         "mixed stage A %llu; scene starts %llu, not particle-only %llu, art failed %llu, draws %llu, quads %llu, "
	         "no texture %llu, no program %llu, blend unknown %llu, draw failed %llu, builder not drawn %llu, rest dropped %llu, "
	         "faces emitter %llu, aux missing %llu; set started %llu, extended %llu, dropped %llu, unknown %llu, "
	         "hidden by FOWMask %llu, no art %llu, emitters refused %llu, stops deferred %llu, live %zu",
	         (unsigned long long)d.diverted, (unsigned long long)d.moved, (unsigned long long)d.stopped,
	         (unsigned long long)d.ownerStops, (unsigned long long)d.capped, (unsigned long long)d.notTaken,
	         (unsigned long long)d.mixedStageA, (unsigned long long)k.starts, (unsigned long long)k.notParticleOnly,
	         (unsigned long long)k.artFailed, (unsigned long long)k.draws, (unsigned long long)k.quads,
	         (unsigned long long)k.noTexture, (unsigned long long)k.noProgram, (unsigned long long)k.blendUnknown,
	         (unsigned long long)k.drawFailed, (unsigned long long)k.builderNotDrawn, (unsigned long long)k.restDropped,
	         (unsigned long long)k.facesEmitter, (unsigned long long)k.auxMissing, (unsigned long long)e.started,
	         (unsigned long long)e.extended, (unsigned long long)e.dropped, (unsigned long long)e.unknown,
	         (unsigned long long)e.notMade, (unsigned long long)e.noArt, (unsigned long long)e.emitterRefused,
	         (unsigned long long)e.stopsDeferred, liveN);
	lines->push_back(b);
}

// Ticket 4989: the unit extras' particle scene (no divert: no record of a fight is taken from the section or the log). Ticket
// 5980: also in an open stream; nothing else of the stream is touched. The library and the install's files are the stream's.
void TriggerStream::openExtraParticles(const std::string& effect)
{
	xscene_.reset();
	xparticlesWhy_.clear();
	xparticleClock_ = srvunits::EffectClock();
	if(effect.empty())
		return;
	if(!cfg_.provider)
		xparticlesWhy_ = "no install files given to the trigger stream";
	else if(!routes_)
		xparticlesWhy_ = "the effect routes did not open: " + effectsWhy_;
	else
	{
		c5r::effects::ParticleEffectArt art;
		std::string aw;
		if(!c5r::effects::resolveParticleEffect(*fxlib_, *cfg_.provider, effect, art, &aw))
			xparticlesWhy_ = effect + ": " + aw;
		else
			xscene_.reset(new SrvParticleScene(*cfg_.provider, *fxlib_));
	}
}

// Ticket 4989
void TriggerStream::extraParticlesFrame(double nowMs)
{
	if(!xscene_)
		return;
	const double dt = xparticleClock_.take(nowMs);
	xscene_->tick((float)dt);
}

}  // namespace srveffects
