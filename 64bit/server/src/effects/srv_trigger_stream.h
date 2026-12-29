// srv_trigger_stream.h - the trigger stream as one object for a host (the server's UnitsHost, unitfeed's offline runs):
// the emitter, its sinks (the <base>.Trig section and / or the offline trigger log), the 3D scripts' loop flags read from
// the install and the database, $(WEAPON) from the database's weapon rows and the controller's members, the units' roots
// from the host's scene, and the tap the unit runner calls (epic 0042, ticket 4722; unit-combat-server.md 11.5).
// Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "c5models/art.h"
#include "c5models/effect_xml.h"
#include "c5r/effects/effect_routes.h"
#include "c5r/effects/model_effects.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/heightfield/heightfield.h"
#include "c5r/unitanim/combat.h"
#include "c5r/unitanim/controller.h"
#include "srv_effect_routes.h"
#include "srv_fight_geometry.h"
#include "srv_particle_divert.h"   // 4790: ParticleDivert, its counters
#include "srv_trigger_emitter.h"
#include "srv_trigger_logsink.h"
#include "srv_trigger_tap.h"
#include "srv_walk_effects.h"
#include "units/srv_units_core.h"

namespace srveffects {

struct TriggerStreamConfig
{
	std::wstring section;            // <base> of the frame section: the stream maps <base>.Trig ("" = no section)
	std::string logPath;             // the offline trigger log (D137; "" = none). Names from the install: outside git
	std::wstring install;            // the game install: its *3DScripts.xml files give the loop flags
	EmitterParams params;
	bool requireRouteS = true;       // R9 (ticket 4783): the section's records only while the shell answers ARMED
	// 4728: a fight's effects through 4793's routes (srv_effect_routes.h): the install's effect library (files and
	// provider: the host's GameFiles and its provider, both outliving the stream), the bones (strings: the .gr2 string
	// databases, may be null), 4792's flight planner with the core's target (srv_fight_geometry.h). effects false, or no
	// files / provider: no routes, the stream as 4722 built it (effect triggers go to the emitter unresolved).
	bool effects = true;
	const c5r::gamefs::GameFiles* files = nullptr;
	c5m::FileProvider* provider = nullptr;
	const c5m::StringDatabase* strings = nullptr;
	bool bones = true;               // false: effects start at the figure's position (no bone posing)
	RouteParams routes;
	// Ticket 5052 (rule A, unit-combat-server.md 18.25; strikerWeapon default ON since the live pair, MC #10847,
	// unit-combat-server.md 18.25.2; plotTerrain default ON since its live check, MC #11356, 18.25.4 / 18.25.5; was off,
	// MC #10565):
	// strikerWeapon (render_test_units_trigger_striker_weapon): a unit that does not strike in its running fight (the
	// defender when DefenderStrikes is false, srv_trigger_emitter.h) takes its opponent's figure-0 member weapon for
	// $(WEAPON) (the sound tag for a Sound, the weapon tag for an Effect); a city opponent leaves its own (counted). Off:
	// every figure its own member's weapon, the rule before 5052.
	bool strikerWeapon = true;
	// Ticket 5055 (with strikerWeapon; unit-combat-server.md 18.30): a Sound's $(WEAPON) is the striker's for every unit
	// struck in its running fight, as stock names both sides of a melee: the defender's by its attacker whether it strikes
	// back or not, the attacker's by its defender when the defender strikes back (FightWeaponRoles::namer's `struck`).
	// When that name is no script of the unit, the emitter tries the unit's own weapon (Substitutions::weaponFallback).
	// Effects keep 5052's rule. Its own key (MC #11607): render_units_trigger_striker_melee, default 1. It refines the
	// striker-weapon naming and is in effect only when strikerWeapon is on too (strikerMelee() below): strikerWeapon off is
	// the rule before 5052 whatever this says; false with strikerWeapon on (the key at 0, the offline tools'
	// --no-[trigger-]striker-melee) is 5052's rule exactly.
	bool strikerMelee = true;
	// Ticket 5058 (with strikerWeapon; unit-combat-server.md 18.34): a Sound's $(WEAPON) whose striker is a city takes the
	// city's weapon by its owner's era (CityWeaponTag: era 0 CITY_EARLY, 1 CITY_MID, 2 CITY_LATE, 3 and up CITY_EARLY,
	// stock's selector), the era read from the owner's player record at the fight's start (useCore); the unit's own weapon
	// is the emitter's second try when that name is no script of the unit. Era not known (no core, no record): the unit's
	// own as before. Host key render_units_trigger_city_era (default 1; absent in a bundle = 0). Off (the offline tools'
	// --no-[trigger-]city-era): the rule before 5058 exactly. Effects unchanged.
	bool cityEra = true;
	// plotTerrain (render_test_units_trigger_terrain): the Terrains / Features EffectTypeTag rows are read at open
	// (plotTags()) for the host's UnitTerrainFn (setUnitTerrain). Off: not read; $(TERRAIN) as before 5052 (the host's
	// function, else DIRT).
	bool plotTerrain = true;
	// Ticket 0795 (fallback B of 0784; unit-server-scene.md 19.16): the prop route (srv_walk_effects.h): the units'
	// model-effect props of shell/common/vp_walk_effects.h drawn at the server's own figures (propsFrame), and the
	// section's propsGen set so that the shell drops the EXE's copy of those names. Needs the effect routes' files and
	// provider (the bones). The host's: render_units_props (internal, default 0 until the owner's D237 check; lead-0673
	// #18177) alone since D316 (ticket 0896; it also needed VP64Options.ini [Renderer] HideTreadEffect = 1, a key that is gone:
	// the tread filter is always on). Off: nothing of 0795 runs, the section's propsGen
	// stays 0 (the shell keeps fallback C).
	bool props = false;
	PropParams propParams;
	// Ticket 4791 (route S stage B, E6; effects-formats.md 17): render_model_effects (default 0, D255). On, with the effect
	// routes open: the records of a model-only VisEffect (c5r::effects::isModelOnlyEffect: models only, no particles, no
	// children; the tread prop is one) do not reach the section while route S is taken; they start, move and stop the
	// instances of modelEffects(), which the units host draws after its units. The offline log keeps every record. With no
	// section (the offline runs) the records go on to the log and the instances are kept as well. Off: nothing of 4791 runs.
	bool modelEffects = false;
	// Ticket 4790 stage 2 (route S stage B, E5; effects-server.md 5.13.1): render_particles (default 0, D255). On, with the
	// effect routes open: the records of a particle-only VisEffect (c5r::effects::isParticleOnlyEffect: particles, no
	// model, no child, no sound: D211) go to particles() (srv_particle_divert.h, in front of the ModelDivert) instead of
	// the section while route S is taken; the units host ticks and draws them. Mixed particle and model VisEffects stay
	// stage A (counted). The offline log keeps every record. Off: nothing of 4790 runs.
	bool particles = false;
	// Ticket 4989 (AircraftDamageSmoke; research/05 extras-units.md 4989): the unit extras' own particle instances
	// (srvunits::UnitsExtras::particleEffect(), a particle-only VisEffect of the install), in a scene of their own,
	// extraParticles(), with no divert: every fight record goes on exactly as without it, with or without `particles`.
	// Empty (no unit extra wants particles): nothing of 4989 runs.
	std::string extraParticleEffect;
};

// Ticket 5052 (T): the Terrains and Features rows' EffectTypeTag by ID. False with why (out then holds what was read).
bool loadPlotTags(c5m::TableSource& db, PlotTags& out, std::string& why);

// Ticket 5052: what the two knobs did (TriggerStream::nameCounters()).
struct NameCounters
{
	uint64_t strikerNamed = 0;       // (W) $(WEAPON) values taken from the opponent's figure 0
	uint64_t strikerCity = 0;        // (W) a non-striking unit whose opponent is a city: its own weapon kept
	uint64_t strikerNoWeapon = 0;    // (W) the opponent's figure 0 has no weapon row: the name is not sent
	uint64_t strikerFallback = 0;    // 5055: a striker-named Sound that was no script, tried with the unit's own weapon
	uint64_t strikerCityEra = 0;     // 5058: a Sound's $(WEAPON) given by a striking city's era (CityWeaponTag)
	uint64_t plotFeature = 0, plotTerrain = 0, plotDirt = 0;   // (T) the tag's source per lookup (PlotTags::tagOf)
	uint64_t plotNoTable = 0;        // (T) the host had no plot table (or the unit no plot): DIRT (also terrainStandIn)
};

// Where a unit stands (the host's scene) and what its plot is made of. Both may be unset: a unit then has no position
// (its records are not sent, counted noPosition) and $(TERRAIN) takes DIRT (counted terrainStandIn).
using UnitRootFn = std::function<bool(int32_t player, int32_t unit, float out[3])>;
using UnitTerrainFn = std::function<bool(int32_t player, int32_t unit, std::string& effectTypeTag)>;

// Ticket 5801: the rows of a database, read beforehand: each query asked of keepFrom() is kept with its answer (a failure
// too) and given again without the database. A query that was not kept goes to `from` and is counted.
class RowsKept : public c5m::TableSource
{
public:
	void keepFrom(c5m::TableSource* db) { keep_ = db; }   // null: from now on answers only
	void elseFrom(c5m::TableSource* db) { else_ = db; }
	bool rows(const std::string& table, const std::vector<std::string>& columns, std::vector<c5m::DbRow>& out, c5m::Error* err) override;
	size_t missed() const { return missed_; }

private:
	struct Answer
	{
		bool ok = false;
		std::vector<c5m::DbRow> rows;
		c5m::Error err;
	};
	std::map<std::string, Answer> kept_;
	c5m::TableSource* keep_ = nullptr;
	c5m::TableSource* else_ = nullptr;
	size_t missed_ = 0;
};

// Ticket 5801 (live-options.md 6.16): what TriggerStream::open reads from the install and the database, read beforehand on
// another thread, for a switch of ServerCombat in the running game. Read once, then only read from; the scripts and the
// effect library are shared with every stream opened with it.
struct TriggerStreamData
{
	std::shared_ptr<const ScriptTable> scripts;
	std::shared_ptr<const c5m::EffectLibrary> effects;   // null: not read (effectsWhy; "" = not asked for)
	std::string effectsWhy;
	RowsKept rows;
	double scriptsMs = 0, rowsMs = 0, effectsMs = 0;
};
// cfg's install, plotTerrain, effects, files and provider count. False: cancelled, or no script was found (why).
bool readTriggerStreamData(const TriggerStreamConfig& cfg, c5m::TableSource& db, const std::atomic<bool>* cancel, TriggerStreamData& out,
                           std::string& why);

class SrvParticleScene;   // 4790 (srv_particle_scene.h)
class ModelDivert;         // 4791 (srv_model_divert.h; 5376: moved there out of TriggerStream)

class TriggerStream
{
public:
	TriggerStream();
	~TriggerStream();
	TriggerStream(const TriggerStream&) = delete;
	TriggerStream& operator=(const TriggerStream&) = delete;
	// Reads the loop flags and the weapon and combat tables, opens the sinks. False with why (nothing is sent then).
	// Ticket 5801: with data (readTriggerStreamData, of the same install and database) nothing is read here.
	bool open(const TriggerStreamConfig& cfg, c5m::TableSource& db, std::string& why, TriggerStreamData* data = nullptr);
	void setUnitRoot(UnitRootFn f) { root_ = std::move(f); }
	// The server's own roots: a unit's newest position (mode exe, UnitsCore::rootOf), else its plot's centre on the
	// frame's height grid (z = the grid's height there). Replaces setUnitRoot. The core outlives the stream; the grid is
	// the frame's (setGrid each frame; null: no position).
	void useCore(const srvunits::UnitsCore* core);
	void setGrid(const c5r::heightfield::HeightGrid* grid)
	{
		grid_ = grid;
		if(geo_)
			geo_->setGrid(grid);   // 4728
		if(pdivert_)
			particleFogToDivert();   // 4790: the fog's plots on this frame's grid
	}
	void setUnitTerrain(UnitTerrainFn f) { terrain_ = std::move(f); }
	AnimTriggerTap* tap() { return tap_.get(); }
	TriggerEmitter* emitter() { return em_.get(); }
	// The orderly stop: the section's magic cleared (R6), the log closed. False with why when the log could not be closed.
	bool close(std::string& why);
	size_t scripts() const { return scripts_ ? scripts_->size() : 0; }
	uint64_t terrainStandIn() const;
	// Ticket 5052 (T): a plot's $(TERRAIN) by stock's rule (PlotTags::tagOf on the tags read at open with
	// cfg.plotTerrain; counted in nameCounters()). Always true (DIRT when no tag; no tags read: DIRT).
	bool plotTag(int32_t terrainId, int32_t featureId, std::string& out);
	const PlotTags& plotTags() const { return plotTags_; }
	const std::string& plotTagsWhy() const { return plotTagsWhy_; }   // "" when read (or not asked for)
	NameCounters nameCounters() const;
	bool strikerWeapon() const { return cfg_.strikerWeapon; }
	bool strikerMelee() const { return cfg_.strikerWeapon && cfg_.strikerMelee; }   // 5055
	bool cityEra() const { return cfg_.strikerWeapon && cfg_.cityEra; }   // 5058
	bool plotTerrain() const { return cfg_.plotTerrain; }
	const SectionSink* section() const { return sec_.get(); }
	// R9 (ticket 4783): once per frame: the shell's answer read, the decision taken; the lines for the host's log.
	void pollRouteS(std::vector<std::string>& lines);
	// Ticket 5794 (R10): the EXE event ids of the fights the shell let go since the last call (SectionSink::takeGivenUp).
	void takeGivenUp(std::vector<uint32_t>& ids, std::vector<std::string>& lines);
	// Ticket 5798 (R11): once per drawn frame: the seconds the fight clock took of it (SectionSink::fightTime).
	void fightTime(double step);
	// Ticket 5819 (R13): milliseconds of this frame in which the fights stood (SectionSink::standTime).
	void standTime(double ms);
	void unseenFrame(int64_t frameId);   // ticket 5806 (R12; SectionSink::unseenFrame)
	// 4728: the effect routes (null: none; effectsWhy() says why when they were asked for), the geometry (always).
	EffectRoutes* routes() { return routes_.get(); }
	const std::string& effectsWhy() const { return effectsWhy_; }
	FightGeometry* geometry() { return geo_.get(); }
	// 4728: the fight's start (AnimTriggerTap::fightArt): its units' art through the host's art source, the projectile
	// effects' speeds applied to `tables` for their members (applyEffectSpeeds, once per member). Returns the weapons
	// changed.
	size_t fightArt(const srvunits::Fight& f, c5r::unitanim::Controller& c, c5r::unitanim::ArtSource& art,
	                c5r::unitanim::CombatArtTables& tables);

	// Ticket 0795: one frame of the prop route, after the frame's prepare and before its slot is READY (R1): the figures
	// of the three wrap copies' plans (a unit once, its first drawn copy, copy 0 first), their programs in `c`, the unit
	// extras' xforms (BuiltFrame::xforms, ApplyUnitXforms' rule), the frame's clock (ms). Lines for the host's log (LOUD
	// ones and one `units props` counters line every 30 s while props live). Nothing when the route is off; its records
	// are written only while route S is TAKEN (every live prop stopped when it is no longer).
	void propsFrame(const c5r::units::FramePlan* plans, const bool* planOk, size_t copies, const c5r::unitanim::Controller& c,
	                const std::map<int64_t, srvunits::UnitXform>& xforms, double nowMs, std::vector<std::string>& lines);
	WalkEffects* props() { return props_.get(); }
	const std::string& propsWhy() const { return propsWhy_; }

	// Ticket 4791: the model effects the server draws (null while cfg.modelEffects is off or the routes did not open;
	// modelEffectsWhy() says why when they were asked for), the library their names resolve in, and once per frame the
	// tick (age += the frame's dt, ended instances dropped; nowMs the frame's clock).
	const c5r::effects::ModelEffectSet* modelEffects() const;
	const std::string& modelEffectsWhy() const { return modelEffectsWhy_; }
	const c5m::EffectLibrary& effectLibrary() const { return *fxlib_; }
	void modelEffectsFrame(double nowMs);
	uint64_t modelEffectsDiverted() const;   // EffectStart records taken from the section so far

	// Ticket 4790 stage 2: the server's particle scene (null while cfg.particles is off, the routes did not open or the
	// install has no particle-only VisEffect; particlesWhy() says why when they were asked for), the divert's counters, the
	// fog for FOWMask (the host's table, as setPlotStates; not owned: valid until the next call) and once per frame the
	// tick (nowMs the frame's clock; the lasting cap after it).
	SrvParticleScene* particles();
	const std::string& particlesWhy() const { return particlesWhy_; }
	ParticleDivertCounters particleDivertCounters() const;
	void setParticleFog(const uint8_t* states, size_t n, uint32_t mapW, uint32_t mapH);
	// Stage 4 (the live look's pass words): with lines given, one 'units particles (4790): ...' line of the divert's and
	// the scene's counters, at most every 10 s and only when one of them changed (0795's props line pattern).
	void particlesFrame(double nowMs, std::vector<std::string>* lines = nullptr);
	// Ticket 4989: the unit extras' particle scene (null unless cfg.extraParticleEffect or openExtraParticles named one, the effect routes opened
	// and that effect resolves as a particle-only VisEffect of the install; extraParticlesWhy() says why when it was
	// named), and its tick by the frame's clock (nothing without the scene).
	SrvParticleScene* extraParticles() { return xscene_.get(); }
	const std::string& extraParticlesWhy() const { return xparticlesWhy_; }
	// Ticket 5980: that scene made anew in an open stream ("": none), as open() makes it; for an extra switched on in the
	// running game. No fight, record, tap or route S answer is touched. Not while a frame job runs.
	void openExtraParticles(const std::string& effect);
	void extraParticlesFrame(double nowMs);

	class Subs;

private:
	std::unique_ptr<SectionSink> sec_;
	std::unique_ptr<LogSink> log_;
	std::unique_ptr<TeeSink> tee_;
	std::unique_ptr<ModelDivert> divert_;         // 4791: between the emitter and the section (outlives em_)
	std::unique_ptr<SrvParticleScene> pscene_;    // 4790: the particle-only VisEffects (outlives pdivert_)
	std::unique_ptr<ParticleDivert> pdivert_;     // 4790: in front of divert_ (outlives em_)
	std::unique_ptr<TriggerEmitter> em_;
	std::unique_ptr<AnimTriggerTap> tap_;
	std::unique_ptr<Subs> subs_;
	std::unique_ptr<FightGeometry> geo_;          // 4728: the positions (figures, bones) and the flight planner
	std::shared_ptr<const c5m::EffectLibrary> fxlib_{std::make_shared<c5m::EffectLibrary>()};   // 4728; never null
	std::unique_ptr<SrvParticleScene> xscene_;    // 4989: the unit extras' particles (after fxlib_: destroyed before it)
	std::string xparticlesWhy_;
	srvunits::EffectClock xparticleClock_;
	std::unique_ptr<c5r::effects::EffectNames> names_;
	std::unique_ptr<EffectRoutes> routes_;
	std::string effectsWhy_;
	std::set<std::string> speedDone_;             // members whose speeds were applied
	c5r::unitanim::Controller* ctl_ = nullptr;    // the runner's controller (its trigger files), from the first fight
	const srvunits::UnitsCore* core_ = nullptr;
	std::shared_ptr<const ScriptTable> scripts_;
	UnitRootFn root_;
	UnitTerrainFn terrain_;
	const c5r::heightfield::HeightGrid* grid_ = nullptr;
	TriggerStreamConfig cfg_;                     // 5052: the knobs as opened
	PlotTags plotTags_;                           // 5052 (T)
	std::string plotTagsWhy_;
	int32_t ownerEra(int32_t owner) const;        // 5058: the player record's era (-1: no core, no record)
	// 0795: the prop route (its own poser: the props' members' clips, not the fights')
	std::unique_ptr<c5r::effects::BonePoser> propPoser_;
	std::unique_ptr<PoserBones> propBones_;
	std::unique_ptr<WalkEffects> props_;
	std::string propsWhy_;
	std::vector<PropFigure> propFigs_;
	srvunits::EffectClock propsClock_;
	double propsLineMs_ = -1;
	bool propsTaken_ = false;
	// 4791: why the model effects are off when asked for, their frame clock (the diverter is declared before em_)
	std::string modelEffectsWhy_;
	srvunits::EffectClock modelClock_;
	// 4790: why the particles are off when asked for, their frame clock, the host's fog table (grid_ gives its plots)
	std::string particlesWhy_;
	srvunits::EffectClock particleClock_;
	double particleLineMs_ = -1;   // stage 4: the counters line's last time and the sum it carried
	uint64_t particleLineSum_ = 0;
	const uint8_t* pfog_ = nullptr;
	size_t pfogN_ = 0;
	uint32_t pfogW_ = 0, pfogH_ = 0;
	void particleFogToDivert();
};

// The loop flags of every *3DScripts.xml under <install>\Assets (Assets\Sounds first, then the rest in path order), then
// the database's Audio_3DSounds rows (ScriptID, Looping). Returns the rows read.
// cancel (may be null): looked at before each file.
size_t loadScriptTable(const std::wstring& install, c5m::TableSource* db, ScriptTable& out, const std::atomic<bool>* cancel = nullptr);

}  // namespace srveffects
