// srv_live_handover.h - group C of the options in a running game: the table of the options whose hand-over is built and the
// server.cfg lookup with their live values (epic 5671, ticket 5728; research/06-tooling-and-workflows/live-options.md 6.2).
// Header only, no renderer header: ApplyRenderLiveOptions (srv_render_host.cpp) and the offline tests use the same code.
//
// A group C option (a drawing pass moves between the EXE and the server) reaches the server as a server.cfg line the proxy
// writes at its boot: "<key>=1" for the value 1, no line for 0. A live value takes the place of that line, and only of it:
// the option's start value says which line the proxy wrote; any other answer of the lookup is a test's own line and wins
// over the live value, as it wins over the option at a start. (A test's line equal to the proxy's cannot be told from it
// and follows the live value: the rule of [Performance] RenderFrameJobs since ticket 5670.)
#pragma once

#include "vp64_options.h"

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace srvrender {

// Ticket 5730: a line the proxy writes beside an option's own one when the value is 1. It comes and goes with the option
// where the proxy wrote it (or none); a test's own line wins.
struct LiveHandOverFollower
{
	const char* key;
	const char* value;
};

struct LiveHandOverRow
{
	Vp64Opt::Id id;    // an option of group C with the values 0 and 1
	const char* key;   // the server.cfg key of its line
	const LiveHandOverFollower* followers = nullptr;   // ended by a null key; null: none
	Vp64Opt::Id with = Vp64Opt::kCount;   // ticket 5731: the proxy writes the line only while this option is on too
	bool on(const Vp64Opt::Options& o) const { return o.value[id] != 0 && (with == Vp64Opt::kCount || o.value[with] != 0); }
};

struct LiveHandOverTable
{
	const LiveHandOverRow* rows;
	size_t count;
	const LiveHandOverRow* find(Vp64Opt::Id id) const
	{
		for(size_t i = 0; i < count; ++i)
			if(rows[i].id == id)
				return &rows[i];
		return nullptr;
	}
};

// The options whose hand-over is built and tested: one row per option, added by the ticket that builds it, before the last
// row. An option of group C without a row keeps the start's value in the renderer, with a line that says so.
inline LiveHandOverTable LiveHandOverRows()
{
	static const LiveHandOverFollower kUnits[] = {
	    {"render_units_passes", "1"}, {"render_units_positions", "exe"}, {nullptr, nullptr}};
	static const LiveHandOverRow k[] = {
	    {Vp64Opt::kServerCities, "render_cities"},         // ticket 5728 (landmarks/srv_model_r5.h ModelHandOver)
	    {Vp64Opt::kServerLandmarks, "render_landmarks"},   // ticket 5728
	    {Vp64Opt::kServerMinimap, "render_minimap"},       // ticket 5729 (the proxy's route (a) decides who draws)
	    {Vp64Opt::kServerPath, "render_path"},             // ticket 5729 (proxy_ui_bridge.h OverlayOwner)
	    {Vp64Opt::kServerArc, "render_arc"},               // ticket 5729
	    {Vp64Opt::kServerUnits, "render_units", kUnits},   // ticket 5730 (units/srv_units_mode.h UnitHandOver)
	    // ticket 5731 (units/srv_units_scene.h SceneUnits::setTriggers): the fights of the units the server draws
	    {Vp64Opt::kServerCombat, "render_units_triggers", nullptr, Vp64Opt::kServerUnits},
	    {Vp64Opt::kCount, ""}   // the end, not counted
	};
	return {k, sizeof(k) / sizeof(k[0]) - 1};
}

// Whether the lookup's answer for a row's key is the line the proxy wrote for the start's value
inline bool LiveHandOverProxyLine(const std::string& given, int startValue) { return given == (startValue != 0 ? "1" : ""); }

// Ticket 5731: the same for a row whose line goes with another option's: a test's own line for either wins
inline bool LiveHandOverProxyRow(const LiveHandOverRow& r, const std::function<std::string(const char*)>& get,
                                 const Vp64Opt::Options& start, const LiveHandOverTable& t)
{
	const LiveHandOverRow* w = r.with == Vp64Opt::kCount ? nullptr : t.find(r.with);
	return LiveHandOverProxyLine(get(r.key), r.on(start) ? 1 : 0) && (!w || LiveHandOverProxyLine(get(w->key), w->on(start) ? 1 : 0));
}

// get with the live value (values) in the place of each line the proxy wrote. A live 0 is given as "0", not as no line, so
// that the parse sets it whatever its own default is. get, start and values must outlive the result.
inline std::function<std::string(const char*)> LiveHandOverLookup(const std::function<std::string(const char*)>& get,
                                                                  const Vp64Opt::Options& start, const Vp64Opt::Options& values,
                                                                  LiveHandOverTable t)
{
	return [&get, &start, &values, t](const char* key) -> std::string {
		const std::string given = get(key);
		for(size_t i = 0; i < t.count; ++i)
		{
			const LiveHandOverRow& r = t.rows[i];
			const int was = r.on(start) ? 1 : 0, is = r.on(values) ? 1 : 0;
			if(was == is)
				continue;
			if(std::string(r.key) == key)
				return LiveHandOverProxyRow(r, get, start, t) ? (is != 0 ? "1" : "0") : given;
			for(const LiveHandOverFollower* f = r.followers; f && f->key; ++f)   // ticket 5730: only with the option's own line
				if(std::string(f->key) == key)
					return given == (was != 0 ? f->value : "") && LiveHandOverProxyLine(get(r.key), was) ? (is != 0 ? f->value : "") : given;
		}
		return given;
	};
}

enum LiveHandOverResult
{
	kHandOverNone = 0,   // not of group C, or not changed
	kHandOverLive,       // let through
	kHandOverTestKey,    // a test's own server.cfg line wins over it
	kHandOverHeld        // no row: the renderer keeps the start's value
};

// What becomes of an option that a revision changed from before to after (the options as the proxy sent them)
inline LiveHandOverResult LiveHandOverOf(Vp64Opt::Id id, const std::function<std::string(const char*)>& get,
                                         const Vp64Opt::Options& start, const Vp64Opt::Options& before,
                                         const Vp64Opt::Options& after, LiveHandOverTable t)
{
	if(Vp64Opt::Definition(id).live != Vp64Opt::kLiveHandOver || before.value[id] == after.value[id])
		return kHandOverNone;
	const LiveHandOverRow* r = t.find(id);
	if(!r)
		return kHandOverHeld;
	return LiveHandOverProxyRow(*r, get, start, t) ? kHandOverLive : kHandOverTestKey;
}

// The values the renderer takes of `after`: group E (from the next start of the game) and the options of group C without a
// row keep the start's
inline void LiveHandOverValues(const Vp64Opt::Options& after, const Vp64Opt::Options& start, LiveHandOverTable t,
                               Vp64Opt::Options& out)
{
	out = after;
	for(int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const unsigned char live = Vp64Opt::Definition((Vp64Opt::Id)i).live;
		if(live == Vp64Opt::kLiveNextStart || (live == Vp64Opt::kLiveHandOver && !t.find((Vp64Opt::Id)i)))
		{
			out.value[i] = start.value[i];
			out.fromFile[i] = start.fromFile[i];
		}
	}
}

// ---- ticket 5732 (live-options.md 6.5): the options the renderer takes at a load ---------------------------------------
// Options of the table's group "from the next load" whose two sides must change at the same load: the EXE's side is
// switched by the proxy before it forwards ICvGame1::Init or ::Read (proxy_live_apply.h kLoadOptions, the same options),
// the renderer's when the new game's field arrives (Scene::tapPoll). One row per option: the values 0 and 1, the server.cfg
// line as in LiveHandOverRows. Each is picture only in a network game (proxy_live_apply.h says why).
inline LiveHandOverTable LiveNextLoadRows()
{
	static const LiveHandOverRow k[] = {
	    {Vp64Opt::kServerFarmFields, "render_farmfields"},
	    {Vp64Opt::kCount, ""}   // the end, not counted
	};
	return {k, sizeof(k) / sizeof(k[0]) - 1};
}

// Who has which value: a revision in play changes nothing here. The proxy's word that a load begins (OnMessage: a revision
// it already has) arms the values of that revision; the first field that arrives after it takes them, once. A field without
// the word (the same game's terrain copied again) takes nothing, so a running game keeps its value.
// The first value is what the server.cfg line gives (the proxy wrote it from its own read of the file), not the server's
// own read: the file may change between the two reads, and the EXE's side runs with the proxy's. Every boot of the proxy
// starts a server process of its own, so this is also the first value after a change of the mods.
using LiveLineGet = std::function<std::string(const char*)>;
class LiveNextLoad
{
public:
	explicit LiveNextLoad(LiveHandOverTable rows = LiveNextLoadRows()) : m_rows(rows) {}
	// any thread
	void loadBegins(const Vp64Opt::Options& o, int revision)
	{
		std::lock_guard<std::mutex> hold(m_mx);
		m_armed = values(o);
		m_armedRev = revision;
		m_due = true;
	}
	// The rest: the render thread. get: server.cfg as the server read it (asked at the first call only).
	// At a new game's field: true when a load was announced; before = the values the game before had, per row.
	bool take(const LiveLineGet& get, int& revision, std::vector<int>& before)
	{
		if(!m_due)
			return false;
		init(get);
		std::lock_guard<std::mutex> hold(m_mx);
		m_due = false;
		revision = m_armedRev;
		before = m_running;
		m_running = m_armed;
		return true;
	}
	int running(const LiveLineGet& get, size_t row)
	{
		init(get);
		return m_running[row];
	}
	// The running game's values in the place of the revision's
	void keep(const LiveLineGet& get, Vp64Opt::Options& io)
	{
		init(get);
		for(size_t i = 0; i < m_rows.count; ++i)
			io.value[m_rows.rows[i].id] = m_running[i];
	}

private:
	std::vector<int> values(const Vp64Opt::Options& o) const
	{
		std::vector<int> v;
		for(size_t i = 0; i < m_rows.count; ++i)
			v.push_back(o.value[m_rows.rows[i].id]);
		return v;
	}
	void init(const LiveLineGet& get)
	{
		for(size_t i = m_running.size(); i < m_rows.count; ++i)
			m_running.push_back(get && get(m_rows.rows[i].key) == "1" ? 1 : 0);
	}
	const LiveHandOverTable m_rows;
	std::mutex m_mx;              // m_armed, m_armedRev; nothing is called while it is held
	std::atomic<bool> m_due{false};
	std::vector<int> m_armed;
	int m_armedRev = -1;
	std::vector<int> m_running;   // the render thread's
};

// Whether server.cfg's line for a row is a test's own, which wins as at a start: a line the proxy never writes. No line at
// all is always the proxy's (its value 0), also when the server's own read of the file gave 1.
inline bool LiveNextLoadTestLine(const std::string& given, int startValue)
{
	return !given.empty() && !LiveHandOverProxyLine(given, startValue);
}

// get with the running game's value (values, after LiveNextLoad::keep) in the place of each line the proxy wrote, "0" for 0.
// get, start and values must outlive the result.
inline LiveLineGet LiveNextLoadLookup(const LiveLineGet& get, const Vp64Opt::Options& start, const Vp64Opt::Options& values)
{
	return [&get, &start, &values](const char* key) -> std::string {
		const std::string given = get(key);
		const LiveHandOverTable t = LiveNextLoadRows();
		for(size_t i = 0; i < t.count; ++i)
			if(std::string(t.rows[i].key) == key && !LiveNextLoadTestLine(given, start.value[t.rows[i].id]))
				return values.value[t.rows[i].id] != 0 ? "1" : "0";
		return given;
	};
}

// The process's own: OnMessage (srv_options.cpp) arms it, the renderer takes it
inline LiveNextLoad& LiveNextLoadSlot()
{
	static LiveNextLoad s;
	return s;
}

}  // namespace srvrender
