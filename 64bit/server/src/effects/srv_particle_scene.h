// srv_particle_scene.h - the server's Fork particles (epic 0042, ticket 4790, E5; route S stage B): the particle
// VisEffects the server simulates (c5r::effects::ParticleEffectSet, 4789's emitters) and draws with the EXE's own Fork
// programs (c5r::effects::ParticleRenderer), once per wrap copy, after the units' scene pass (research/05-graphics-
// composition/effects-server.md 5.13).
// Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// Stage 1 (lead-0042 #34280): this object exists and is tested offline; NOTHING in the product makes or feeds it yet.
// Stage 2 adds the divert beside 4791's ModelDivert (particle-only VisEffects; sounds stay with the EXE's audio, D211),
// server.cfg render_particles (default 0, D255: off = the frame byte for byte as before) and the hook in
// srv_render_scene.cpp after the units' scene pass and before the cloud planes.
#pragma once
#include <d3d11.h>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "c5models/art.h"
#include "c5models/effect_xml.h"
#include "c5r/effects/particle_draw.h"
#include "c5r/effects/particle_effects.h"
#include "srv_particle_divert.h"

namespace srveffects {

// The camera of one draw: the EXE's view and projection (row vectors, as UnitsCamera::view / ::proj) and the world
// distance between two wrap copies (<= 0 or not finite: one copy).
struct ParticleCamera
{
	float view[16] = {};
	float proj[16] = {};
	float wrapPeriod = 0;
};

struct ParticleSceneCounters
{
	uint64_t starts = 0, notParticleOnly = 0, artFailed = 0, draws = 0, quads = 0, noTexture = 0, noProgram = 0;
	uint64_t blendUnknown = 0, drawFailed = 0;
	uint64_t builderNotDrawn = 0, restDropped = 0, facesEmitter = 0, auxMissing = 0;   // stage 3 (5.14.2)
};

class SrvParticleScene : public ParticleTarget   // stage 2: fed by ParticleDivert (srv_particle_divert.h)
{
public:
	// testSwitches (ticket 5424): this scene reads 4794's two TEST ONLY environment variables (below). Only 4790's scene
	// (render_particles = 1) is made with it; 4989's extras scene, which plays without that key, never reads them.
	SrvParticleScene(c5m::FileProvider& files, const c5m::EffectLibrary& lib, bool testSwitches = false);
	~SrvParticleScene() override;

	// ParticleTarget (stage 2): the divert's records; the results are counted in set().counters().
	void particleStart(const c5r::effects::ParticleEffectStart& s) override { start(s); }
	void particleMove(uint32_t handle, const c5r::effects::M4& world, c5r::effects::PlotSight sight) override
	{
		move(handle, world, sight);
	}
	void particleStop(uint32_t handle) override { stop(handle); }
	bool ageOf(uint32_t handle, float& age) const override;

	// The twelve Fork programs from the player's EXE by digest. False with why: the route stays off (the caller logs it
	// LOUD once; D118: no silent fallback).
	bool open(const std::wstring& exePath, std::string* why);
	bool isOpen() const { return open_; }
	// The render device (null: released). GPU objects are made at the first draw on it.
	void setDevice(ID3D11Device* dev);
	void setFog(bool on) { set_.setFog(on); }

	// The trigger stream's records for one VisEffect (by handle). A start resolves the effect's art once (particle-only
	// VisEffects; anything else is counted and refused: NoArt).
	c5r::effects::ParticleEffectSet::Result start(const c5r::effects::ParticleEffectStart& s);
	c5r::effects::ParticleEffectSet::Result move(uint32_t handle, const c5r::effects::M4& world,
	                                             c5r::effects::PlotSight sight);
	c5r::effects::ParticleEffectSet::Result stop(uint32_t handle);
	// World seconds since the last tick (0: a redraw).
	void tick(float dt);
	// Every shown instance's particles into the pass (rtv, dsv, w x h), back to front over every wrap copy.
	c5r::Status draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
	                 uint32_t h, const ParticleCamera& cam);

	const c5r::effects::ParticleEffectSet& set() const { return set_; }
	const ParticleSceneCounters& counters() const { return c_; }
	void setOptions(const c5r::effects::DrawOptions& o) { opts_ = o; }
	// 5422 (effects-server.md 5.30): the simulation options of the emitters started from now (the set's; default: all off)
	void setSimOptions(const c5r::effects::SimOptions& o) { set_.setOptions(o); }

	// Ticket 4790 stage 4 (W287; effects-server.md 5.13.1 "Live look, second attempt"): one TEST ONLY line per instance
	// when it ends (render_particles is a TEST ONLY key), at most kTraceLines per load: the effect, its world position,
	// its pixel under the last camera that drew it (of w x h; -1 never drawn), its sight at the start, the frames that
	// drew it, its peak and total quads (one wrap copy). The host takes them and says them; nothing is drawn by them.
	// W288 (5.13.1 "The third look's causes") appends: the record's scale, the record matrix's rows 0 and 2 (where the
	// effect's x and up point after the bone's turn), the particles' mean offset from the start at the peak frame, the
	// duration (or lasting) and how it ended (its duration, or a stop at an age).
	static constexpr size_t kTraceLines = 64;
	std::vector<std::string> takeTraceLines();

	// Ticket 4794 (W291; effects-server.md 7, stage B against stage A): TEST ONLY per-frame particle stats, written only
	// when the environment names a file in VP64_TEST_PARTICLE_STATS and the scene was made with testSwitches (5424: 4790's
	// scene, i.e. render_particles = 1); else nothing here runs and the scene behaves byte for byte as before.
	// Tab-separated lines: 'I' an instance's start (time, handle, effect, start point, scale, emitters, its pixel of w x h), 'E' one per emitter of it (index, set, +0x21C,
	// +0x1F9, +0x178, frame-0 texture, .psb, block name), 'F' a drawn frame's time, 'S' one per emitter with particles
	// in that frame (quads, the centres' bounds in world units, the mean of keys x tint x 255 as rgba). Times are seconds
	// of the steady clock. At most statsCap lines (kStatsCap by default): the first line past it is not written and one
	// LOUD trace line says so. The file opening (or failing to, LOUD) is said as a trace line too.
	// VP64_TEST_PARTICLE_NODRAW = 1 (also TEST ONLY, also only with testSwitches): the set runs and the stats
	// are written, but nothing is drawn: the control arm's frames (every diverted effect absent, the trigger records
	// as in the drawn arms), the background of 4794's coverage measure. Said as one trace line.
	static constexpr uint64_t kStatsCap = 200000;
	void setStatsCap(uint64_t n) { statsCap_ = n; }   // the tests' cap
	bool statsOn() const { return stats_ != nullptr; }
	uint64_t statsLines() const { return statsLines_; }
	bool noDraw() const { return noDraw_; }

private:
	void statsFrame(const ParticleCamera& cam, uint32_t w, uint32_t h);   // 4794: this frame's lines (called by draw)
	bool statsLine(const char* text);  // false once the cap is reached
	FILE* stats_ = nullptr;
	uint64_t statsLines_ = 0, statsCap_ = kStatsCap;
	bool statsCapped_ = false, noDraw_ = false;
	std::map<uint32_t, std::string> statsSeen_;   // handle -> effect whose I / E lines were written
	struct Trace
	{
		std::string effect;
		float pos[3] = {0, 0, 0};
		int sight = 0, result = 0;
		int px = -1, py = -1;
		uint32_t w = 0, h = 0;
		uint64_t frames = 0, peak = 0, total = 0;
		float scale = 1, duration = 0;   // W288
		bool lasting = false;
		float xAxis[3] = {0, 0, 0}, up[3] = {0, 0, 0};
		float centre[3] = {0, 0, 0};     // the particles' mean offset from pos at the peak frame
		float stopAge = -1;              // a stop's age (-1: ended by its duration)
		uint64_t moves = 0, movesHidden = 0;   // moves, and those after which FOWMask hid it
		float lastMove[3] = {0, 0, 0};
	};
	void traceEnded();   // instances gone from the set: their lines
	void traceLine(uint32_t handle, const Trace& t);
	std::map<uint32_t, Trace> trace_;
	std::vector<std::string> traceOut_;
	size_t traceSaid_ = 0;
	c5m::FileProvider& files_;
	const c5m::EffectLibrary& lib_;
	c5r::effects::ParticleEffectSet set_;
	std::unique_ptr<c5r::effects::ParticleRenderer> renderer_;
	std::map<std::string, bool> failedArt_;
	c5r::effects::DrawOptions opts_;
	ID3D11Device* dev_ = nullptr;
	bool created_ = false, open_ = false;
	ParticleSceneCounters c_;
	std::vector<c5r::effects::DrawItem> items_;
};

}  // namespace srveffects
