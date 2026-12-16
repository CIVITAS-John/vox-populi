// srv_particle_scene.cpp - the server's Fork particles (epic 0042, ticket 4790, E5); see srv_particle_scene.h.
// Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_particle_scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "c5r/shaders/shadersection.h"

namespace srveffects {

using namespace c5r::effects;

SrvParticleScene::SrvParticleScene(c5m::FileProvider& files, const c5m::EffectLibrary& lib, bool testSwitches)
	: files_(files), lib_(lib), renderer_(new ParticleRenderer(files))
{
	if (!testSwitches)
		return;   // ticket 5424: only 4790's scene (render_particles = 1) reads 4794's switches
	// Ticket 4794 (TEST ONLY): the stats file, only when the environment names one. Unset: nothing below runs.
	wchar_t path[1024];
	const DWORD n = GetEnvironmentVariableW(L"VP64_TEST_PARTICLE_STATS", path, 1024);
	if (n > 0 && n < 1024)
	{
		stats_ = _wfopen(path, L"wb");
		char p8[2048] = {};
		WideCharToMultiByte(CP_UTF8, 0, path, -1, p8, sizeof(p8) - 1, nullptr, nullptr);
		if (stats_)
		{
			traceOut_.push_back(std::string("particle stats (4794): writing ") + p8);
			statsLine("# particle stats (4794) v1: I t handle effect x y z scale emitters px py w h | E handle i set blend builder "
			          "flags tex0 psb name live | F t instances | S t handle i quads xmin xmax ymin ymax zmin zmax r g b a");
		}
		else
			traceOut_.push_back(std::string("LOUD: particle stats (4794): cannot open ") + p8);
	}
	wchar_t nd[8];
	const DWORD m = GetEnvironmentVariableW(L"VP64_TEST_PARTICLE_NODRAW", nd, 8);
	if (m == 1 && nd[0] == L'1')
	{
		noDraw_ = true;
		traceOut_.push_back("particle stats (4794): VP64_TEST_PARTICLE_NODRAW=1: the set runs, nothing is drawn");
	}
}

SrvParticleScene::~SrvParticleScene()
{
	renderer_->release();
	if (stats_)
		std::fclose(stats_);
}

// Ticket 4794 (TEST ONLY): one line into the stats file; false (and nothing written) once the cap is reached, with one
// LOUD trace line the first time.
bool SrvParticleScene::statsLine(const char* text)
{
	if (!stats_)
		return false;
	if (statsLines_ >= statsCap_)
	{
		if (!statsCapped_)
		{
			statsCapped_ = true;
			traceOut_.push_back("LOUD: particle stats (4794): the cap of " + std::to_string(statsCap_) +
			                    " lines is reached; the file ends here");
		}
		return false;
	}
	std::fputs(text, stats_);
	std::fputc('\n', stats_);
	++statsLines_;
	return true;
}

// Ticket 4794 (TEST ONLY): this frame's lines: F, then per shown instance its I and E lines once, then an S line per
// emitter with particles (the set's draw records: what draw() is given; one wrap copy).
void SrvParticleScene::statsFrame(const ParticleCamera& cam, uint32_t w, uint32_t h)
{
	if (statsCapped_)
		return;
	const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	char buf[1024];
	std::snprintf(buf, sizeof(buf), "F\t%.6f\t%zu", now, set_.instances().size());
	if (!statsLine(buf))
		return;
	for (const auto& kv : set_.instances())
	{
		const ParticleInstance& in = kv.second;
		if (!in.shown)
			continue;
		auto seen = statsSeen_.find(kv.first);
		if (seen == statsSeen_.end() || seen->second != in.effect)
		{
			statsSeen_[kv.first] = in.effect;
			// the start point's pixel under this frame's camera (the unshifted copy; -1 behind the camera), of w x h
			const float p[4] = {in.world.m[12], in.world.m[13], in.world.m[14], 1.0f};
			float v[4], c[4];
			for (int j = 0; j < 4; ++j)
				v[j] = p[0] * cam.view[j] + p[1] * cam.view[4 + j] + p[2] * cam.view[8 + j] + p[3] * cam.view[12 + j];
			for (int j = 0; j < 4; ++j)
				c[j] = v[0] * cam.proj[j] + v[1] * cam.proj[4 + j] + v[2] * cam.proj[8 + j] + v[3] * cam.proj[12 + j];
			int px = -1, py = -1;
			if (c[3] > 1e-6f && std::isfinite(c[0]) && std::isfinite(c[1]))
			{
				px = static_cast<int>(std::floor((c[0] / c[3] * 0.5f + 0.5f) * static_cast<float>(w)));
				py = static_cast<int>(std::floor((0.5f - c[1] / c[3] * 0.5f) * static_cast<float>(h)));
			}
			std::snprintf(buf, sizeof(buf), "I\t%.6f\t%08x\t%s\t%.3f\t%.3f\t%.3f\t%.4f\t%zu\t%d\t%d\t%u\t%u", now, kv.first,
			              in.effect.c_str(), in.world.m[12], in.world.m[13], in.world.m[14], in.scale, in.emitters.size(), px,
			              py, w, h);
			if (!statsLine(buf))
				return;
			for (size_t i = 0; i < in.emitters.size(); ++i)
			{
				const ParticleEmitterArt* ea = (in.art && i < in.art->emitters.size()) ? &in.art->emitters[i] : nullptr;
				if (!ea)
					continue;
				const EmitterStyle& st = ea->style;
				std::snprintf(buf, sizeof(buf), "E\t%08x\t%zu\t%d\t%u\t%u\t%08x\t%s\t%s\t%s\t%d", kv.first, i,
				              static_cast<int>(st.set), st.blendField, st.builderField, st.flags,
				              st.textures.empty() ? "-" : st.textures[0].c_str(), ea->psb.c_str(), ea->name.c_str(),
				              in.emitters[i] ? 1 : 0);
				if (!statsLine(buf))
					return;
			}
		}
		for (size_t i = 0; i < in.emitters.size(); ++i)
		{
			if (!in.emitters[i] || in.emitters[i]->draws().empty())
				continue;
			const auto& ds = in.emitters[i]->draws();
			double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, c[4] = {0, 0, 0, 0};
			for (const ParticleDraw& d : ds)
			{
				const double p[3] = {d.pos.x, d.pos.y, d.pos.z};
				for (int j = 0; j < 3; ++j)
				{
					lo[j] = (std::min)(lo[j], p[j]);   // parenthesised: windows.h's min / max macros
					hi[j] = (std::max)(hi[j], p[j]);
				}
				for (int j = 0; j < 4; ++j)   // COLOR0 x COLOR1 / 255 as the vertex program takes them (5.14.2 item 4)
					c[j] += static_cast<double>(d.rgba[j]) * d.tint[j] * 255.0;
			}
			const double n = static_cast<double>(ds.size());
			std::snprintf(buf, sizeof(buf), "S\t%.6f\t%08x\t%zu\t%zu\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%.2f\t%.2f",
			              now, kv.first, i, ds.size(), lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], c[0] / n, c[1] / n, c[2] / n,
			              c[3] / n);
			if (!statsLine(buf))
				return;
		}
	}
	std::fflush(stats_);
}

bool SrvParticleScene::open(const std::wstring& exePath, std::string* why)
{
	c5r::shaders::ShaderSection sec;
	c5r::Status s = sec.open(exePath);
	if (s.ok())
		s = renderer_->openPrograms(sec);
	open_ = s.ok();
	if (!open_ && why)
		*why = "Fork programs: " + s.str();
	return open_;
}

void SrvParticleScene::setDevice(ID3D11Device* dev)
{
	if (dev == dev_)
		return;
	renderer_->release();
	dev_ = dev;
	created_ = false;
}

ParticleEffectSet::Result SrvParticleScene::start(const ParticleEffectStart& s)
{
	++c_.starts;
	if (!set_.art(s.effect) && !failedArt_.count(s.effect))
	{
		ParticleEffectArt a;
		std::string why;
		if (!(resolveParticleEffect(lib_, files_, s.effect, a, &why) && set_.addArt(a).ok()))
		{
			failedArt_[s.effect] = true;
			if (why.compare(0, 18, "not particle-only:") == 0)
				++c_.notParticleOnly;
			else
				++c_.artFailed;
		}
	}
	const ParticleEffectSet::Result r = set_.start(s);
	if (r == ParticleEffectSet::Result::Started || r == ParticleEffectSet::Result::Hidden)
	{
		auto it = trace_.find(s.handle);
		if (it != trace_.end() && it->second.effect != s.effect)   // the handle now names another effect: the old one ended
		{
			traceLine(it->first, it->second);
			trace_.erase(it);
		}
		if (!trace_.count(s.handle))
		{
			Trace t;
			t.effect = s.effect;
			t.pos[0] = s.world.m[12];
			t.pos[1] = s.world.m[13];
			t.pos[2] = s.world.m[14];
			t.sight = static_cast<int>(s.sight);
			t.result = static_cast<int>(r);
			t.scale = s.scale;   // W288
			t.duration = s.duration;
			t.lasting = s.lasting;
			for (int j = 0; j < 3; ++j)
			{
				t.xAxis[j] = s.world.m[j];
				t.up[j] = s.world.m[8 + j];
			}
			trace_[s.handle] = t;
		}
	}
	return r;
}

ParticleEffectSet::Result SrvParticleScene::move(uint32_t handle, const M4& world, PlotSight sight)
{
	const ParticleEffectSet::Result r = set_.move(handle, world, sight);
	auto tr = trace_.find(handle);   // W288: the moves (FIRE_QTIP / DUST_TRAIL_SM follow bones) and those that hid it
	auto in = set_.instances().find(handle);
	if (r == ParticleEffectSet::Result::Moved && tr != trace_.end() && in != set_.instances().end())
	{
		++tr->second.moves;
		if (!in->second.shown)
			++tr->second.movesHidden;
		for (int j = 0; j < 3; ++j)
			tr->second.lastMove[j] = world.m[12 + j];
	}
	return r;
}

ParticleEffectSet::Result SrvParticleScene::stop(uint32_t handle)
{
	auto tr = trace_.find(handle);   // W288: how the instance ended (a stop before its duration's end)
	auto in = set_.instances().find(handle);
	if (tr != trace_.end() && tr->second.stopAge < 0 && in != set_.instances().end() && !in->second.stopping)
		tr->second.stopAge = in->second.age;
	return set_.stop(handle);
}

bool SrvParticleScene::ageOf(uint32_t handle, float& age) const
{
	auto it = set_.instances().find(handle);
	if(it == set_.instances().end())
		return false;
	age = it->second.age;
	return true;
}

void SrvParticleScene::tick(float dt)
{
	set_.tick(dt);
	traceEnded();
}

c5r::Status SrvParticleScene::draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv,
                                   uint32_t w, uint32_t h, const ParticleCamera& cam)
{
	if (!open_ || set_.instances().empty())
		return c5r::Status::Ok();
	if (!dev_ || !ctx)
		return c5r::Status::fail(c5r::Err::Device, "particles: no device");
	if (!created_)
	{
		c5r::Status s = renderer_->create(dev_);
		if (!s.ok())
		{
			++c_.drawFailed;
			return s;
		}
		created_ = true;
	}
	std::vector<float> offs;
	if (std::isfinite(cam.wrapPeriod) && cam.wrapPeriod > 0)
		offs = {-cam.wrapPeriod, 0.0f, cam.wrapPeriod};
	set_.collect(items_, offs);
	ForkPass pass;
	pass.rtv = rtv;
	pass.dsv = dsv;
	pass.viewport.Width = static_cast<float>(w);
	pass.viewport.Height = static_cast<float>(h);
	pass.viewport.MaxDepth = 1.0f;
	pass.view = forkView(cam.view, cam.proj);
	sortBackToFront(items_, pass.view);
	// W287: per instance this frame, its quads (one wrap copy) and the pixel of its position under this camera (the
	// first wrap copy inside the target, else the unshifted one)
	for (const auto& kv : set_.instances())
	{
		auto tr = trace_.find(kv.first);
		const ParticleInstance& in = kv.second;
		if (tr == trace_.end() || !in.shown)
			continue;
		uint64_t q = 0;
		for (const auto& e : in.emitters)
			q += e ? e->draws().size() : 0;
		if (q == 0)
			continue;
		Trace& t = tr->second;
		++t.frames;
		t.total += q;
		if (q > t.peak)   // W288: the particles' mean offset from the start at the peak frame
		{
			double c[3] = {0, 0, 0};
			for (const auto& e : in.emitters)
				if (e)
					for (const ParticleDraw& d : e->draws())
					{
						c[0] += d.pos.x;
						c[1] += d.pos.y;
						c[2] += d.pos.z;
					}
			for (int j = 0; j < 3; ++j)
				t.centre[j] = static_cast<float>(c[j] / static_cast<double>(q)) - t.pos[j];
		}
		t.peak = std::max<uint64_t>(t.peak, q);
		t.w = w;
		t.h = h;
		const float shifts[3] = {0.0f, -cam.wrapPeriod, cam.wrapPeriod};
		const int nShifts = (std::isfinite(cam.wrapPeriod) && cam.wrapPeriod > 0) ? 3 : 1;
		for (int k = 0; k < nShifts; ++k)
		{
			const float p[4] = {in.world.m[12] + shifts[k], in.world.m[13], in.world.m[14], 1.0f};
			float v[4], c[4];
			for (int j = 0; j < 4; ++j)
				v[j] = p[0] * cam.view[j] + p[1] * cam.view[4 + j] + p[2] * cam.view[8 + j] + p[3] * cam.view[12 + j];
			for (int j = 0; j < 4; ++j)
				c[j] = v[0] * cam.proj[j] + v[1] * cam.proj[4 + j] + v[2] * cam.proj[8 + j] + v[3] * cam.proj[12 + j];
			if (!(c[3] > 1e-6f) || !std::isfinite(c[0]) || !std::isfinite(c[1]))
				continue;
			const float fx = (c[0] / c[3] * 0.5f + 0.5f) * static_cast<float>(w);
			const float fy = (0.5f - c[1] / c[3] * 0.5f) * static_cast<float>(h);
			if (k == 0 || (fx >= 0 && fy >= 0 && fx < w && fy < h))
			{
				t.px = static_cast<int>(std::floor(fx));
				t.py = static_cast<int>(std::floor(fy));
			}
			if (fx >= 0 && fy >= 0 && fx < w && fy < h)
				break;
		}
	}
	if (stats_)   // ticket 4794 (TEST ONLY, VP64_TEST_PARTICLE_STATS): reads the set only
		statsFrame(cam, w, h);
	if (noDraw_)   // ticket 4794 (TEST ONLY, VP64_TEST_PARTICLE_NODRAW): the control arm draws nothing
		return c5r::Status::Ok();
	ForkDrawStats st;
	c5r::Status s = renderer_->draw(ctx, items_, pass, opts_, &st);
	if (!s.ok())
		++c_.drawFailed;
	c_.draws += st.draws;
	c_.quads += st.quads;
	c_.noTexture += st.noTexture;
	c_.noProgram += st.noProgram;
	c_.blendUnknown += st.blendUnknown;
	c_.builderNotDrawn += st.builderNotDrawn;
	c_.restDropped += st.restDropped;
	c_.facesEmitter += st.facesEmitter;
	c_.auxMissing += st.auxMissing;
	return s;
}

void SrvParticleScene::traceLine(uint32_t handle, const Trace& t)
{
	if (traceSaid_ > kTraceLines)
		return;
	if (traceSaid_++ == kTraceLines)
	{
		traceOut_.push_back("instance lines end here (at most " + std::to_string(kTraceLines) + " per load)");
		return;
	}
	char buf[768];
	char end[64];
	if (t.stopAge >= 0)
		std::snprintf(end, sizeof(end), "a stop at age %.3f", t.stopAge);
	else
		std::snprintf(end, sizeof(end), "%s", t.lasting ? "lasting, no stop seen" : "its duration");
	std::snprintf(buf, sizeof(buf),
	              "instance %08x %s: %s, at (%.1f, %.1f, %.1f), sight %d, pixel (%d, %d) of %u x %u, frames %llu, peak quads "
	              "%llu, quads %llu; scale %.3f, record x (%.2f, %.2f, %.2f), up (%.2f, %.2f, %.2f), peak centre offset (%.1f, "
	              "%.1f, %.1f), duration %.3f%s, end: %s, moves %llu (hidden after %llu), last move at (%.1f, %.1f, %.1f)",
	              handle, t.effect.c_str(),
	              t.result == static_cast<int>(ParticleEffectSet::Result::Hidden) ? "not made (FOWMask)" : "started",
	              t.pos[0], t.pos[1], t.pos[2], t.sight, t.px, t.py, t.w, t.h, static_cast<unsigned long long>(t.frames),
	              static_cast<unsigned long long>(t.peak), static_cast<unsigned long long>(t.total), t.scale, t.xAxis[0],
	              t.xAxis[1], t.xAxis[2], t.up[0], t.up[1], t.up[2], t.centre[0], t.centre[1], t.centre[2], t.duration,
	              t.lasting ? " lasting" : "", end, static_cast<unsigned long long>(t.moves),
	              static_cast<unsigned long long>(t.movesHidden), t.lastMove[0], t.lastMove[1], t.lastMove[2]);
	traceOut_.push_back(buf);
}

void SrvParticleScene::traceEnded()
{
	for (auto it = trace_.begin(); it != trace_.end();)
	{
		if (set_.instances().count(it->first))
		{
			++it;
			continue;
		}
		traceLine(it->first, it->second);
		it = trace_.erase(it);
	}
}

std::vector<std::string> SrvParticleScene::takeTraceLines()
{
	std::vector<std::string> out;
	out.swap(traceOut_);
	return out;
}

}  // namespace srveffects
