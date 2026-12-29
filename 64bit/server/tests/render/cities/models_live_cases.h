// models_live_cases.h - models_test.cpp's cases of group C of the options in a running game (epic 5671, ticket 5728;
// research/06-tooling-and-workflows/live-options.md 6.2). Included once by models_test.cpp, after its stand-ins.
// Written 2026-12-18 for this repository (GPL-3.0-or-later).
#pragma once

#include "srv_live_handover.h"

// ---- the core: the table and the lookup with the live values (srv_live_handover.h) ----
static void CaseLiveHandOverLookup()
{
	using namespace srvrender;
	namespace V = Vp64Opt;
	const LiveHandOverRow rows[] = {{V::kServerCities, "render_cities"}, {V::kServerLandmarks, "render_landmarks"}};
	const LiveHandOverTable t = {rows, 2}, none = {rows, 0};
	std::map<std::string, std::string> cfg;   // server.cfg as the server reads it
	const std::function<std::string(const char*)> get = [&cfg](const char* k) {
		const auto it = cfg.find(k);
		return it == cfg.end() ? std::string() : it->second;
	};
	auto proxy = [&cfg](const V::Options& o) {   // the lines the proxy writes at its boot (proxy_shell.cpp ModelLines)
		cfg.clear();
		cfg["render_units"] = "1";
		if(o.ServerCities())
			cfg["render_cities"] = "1";
		if(o.ServerLandmarks())
			cfg["render_landmarks"] = "1";
	};
	// every start value and every live value of both: the lookup gives what a fresh start with the live values would read
	// ("0" stands for no line: the parse takes both as off)
	for(int s = 0; s < 4; ++s)
		for(int v = 0; v < 4; ++v)
		{
			V::Options start, live;
			start.value[V::kServerCities] = s & 1;
			start.value[V::kServerLandmarks] = s >> 1;
			live = start;
			live.value[V::kServerCities] = v & 1;
			live.value[V::kServerLandmarks] = v >> 1;
			proxy(start);
			const auto look = LiveHandOverLookup(get, start, live, t);
			CHECK((look("render_cities") == "1") == ((v & 1) != 0));
			CHECK((look("render_landmarks") == "1") == ((v >> 1) != 0));
			CHECK(look("render_units") == "1" && look("render_models_source").empty());   // every other key as it is
			// back at the start's value: the proxy's line itself
			const auto back = LiveHandOverLookup(get, start, start, t);
			CHECK(back("render_cities") == get("render_cities") && back("render_landmarks") == get("render_landmarks"));
			// no row: the start's line whatever the live value
			const auto held = LiveHandOverLookup(get, start, live, none);
			CHECK(held("render_cities") == get("render_cities") && held("render_landmarks") == get("render_landmarks"));
		}
	// a test's own line wins over the live value, as it wins over the option at a start
	{
		V::Options start, live;
		start.value[V::kServerCities] = 0;
		live = start;
		live.value[V::kServerCities] = 1;
		proxy(start);
		cfg["render_cities"] = "0";
		CHECK(LiveHandOverLookup(get, start, live, t)("render_cities") == "0");
		CHECK(LiveHandOverOf(V::kServerCities, get, start, start, live, t) == kHandOverTestKey);
		start.value[V::kServerCities] = 1;   // an option of 1 whose line a test turned off
		live.value[V::kServerCities] = 0;
		CHECK(LiveHandOverOf(V::kServerCities, get, start, start, live, t) == kHandOverTestKey);
		cfg["render_cities"] = "2";          // a bad line stays the parse's to refuse
		CHECK(LiveHandOverLookup(get, start, live, t)("render_cities") == "2");
	}
	// the values the renderer takes: the options with a row live, the others of group C and group E the start's
	{
		V::Options start, after, out;
		start.value[V::kServerCities] = 0;
		start.value[V::kServerMinimap] = 0;
		start.value[V::kServerRenderer] = 1;
		after = start;
		after.value[V::kServerCities] = 1;
		after.value[V::kServerMinimap] = 1;       // group C without a row
		after.value[V::kServerRenderer] = 0;      // group E
		after.value[V::kQuickCombatAnimations] = start.value[V::kQuickCombatAnimations] ? 0 : 1;   // neither
		CHECK(V::Definition(V::kServerRenderer).live == V::kLiveNextStart);
		LiveHandOverValues(after, start, t, out);
		CHECK(out.value[V::kServerCities] == 1 && out.value[V::kServerMinimap] == 0 && out.value[V::kServerRenderer] == 1);
		CHECK(out.value[V::kQuickCombatAnimations] == after.value[V::kQuickCombatAnimations]);
		LiveHandOverValues(after, start, none, out);
		CHECK(out.value[V::kServerCities] == 0);
		proxy(start);
		CHECK(LiveHandOverOf(V::kServerCities, get, start, start, after, t) == kHandOverLive);
		CHECK(LiveHandOverOf(V::kServerCities, get, start, start, after, none) == kHandOverHeld);
		CHECK(LiveHandOverOf(V::kServerMinimap, get, start, start, after, t) == kHandOverHeld);
		CHECK(LiveHandOverOf(V::kServerLandmarks, get, start, start, after, t) == kHandOverNone);   // not changed
		CHECK(LiveHandOverOf(V::kServerRenderer, get, start, start, after, t) == kHandOverNone);    // not of group C
	}
	// the table in force: options of group C with the values 0 and 1, each once, each with its own key
	const LiveHandOverTable f = LiveHandOverRows();
	std::set<int> ids;
	std::set<std::string> keys;
	for(size_t i = 0; i < f.count; ++i)
	{
		CHECK(f.rows[i].id < V::kCount);
		const V::Def& d = V::Definition(f.rows[i].id);
		CHECK(d.live == V::kLiveHandOver && d.minValue == 0 && d.maxValue == 1);
		CHECK(ids.insert((int)f.rows[i].id).second && strncmp(f.rows[i].key, "render_", 7) == 0 && keys.insert(f.rows[i].key).second);
	}
}

// The wish for the game database copy (made at a load only) survives a module whose options are all off: the host, the
// minimap and a later switch to on need it (before ticket 5728 configure() took it back).
static void CaseLiveDatabaseWishKept()
{
	SrvFeed::SetEnabled(true);
	SrvFeed::SetModelDatabaseWanted(true);   // as HostStart asks
	std::unique_ptr<ModelsScene> s = MakeModelsScene();
	ModelsOptions o;
	s->configure(o);
	CHECK(SrvFeed::ModelDatabaseWanted());
	o.cities = true;
	s->configure(o);
	CHECK(SrvFeed::ModelDatabaseWanted());
	SrvFeed::SetModelDatabaseWanted(false);
	s->configure(o);   // the module alone still asks (the offline player, a test host)
	CHECK(SrvFeed::ModelDatabaseWanted());
	SrvFeed::SetModelDatabaseWanted(false);
	SrvFeed::SetEnabled(false);
}

// ---- cities and landmarks: who draws a class in each frame of a switch ----

// The compositor and the EXE, one class bit at a time, from their own rules (unit_filter.cpp): the word latched at Present
// P - 1 rules frame P; a class whose keys are in the applied set is droppable while the latch has its bit; the first frame
// it is droppable after one it was not, its draws are HELD (HoldSeenBefore asks for the frame before only, so a class
// known from an earlier switch is held again). One flag per class stands for all its keys.
struct ExeModel
{
	static const uint32_t kBoth = VPMODE_CITIES | VPMODE_LANDMARKS;
	uint32_t latched = 0;        // the latch for the next frame
	uint32_t droppableLast = 0;  // the classes droppable in the frame before
	struct Frame
	{
		uint32_t latched = 0, dropped = 0, held = 0, passedInSet = 0;
		uint32_t drew = 0;   // the classes the EXE draws
	};
	Frame frame(uint32_t inSet)
	{
		Frame f;
		f.latched = latched;
		const uint32_t droppable = latched & inSet & kBoth;
		f.held = droppable & ~droppableLast;
		f.dropped = droppable & droppableLast;
		f.passedInSet = inSet & ~droppable & kBoth;
		f.drew = kBoth & ~f.dropped;
		droppableLast = droppable;
		return f;
	}
};

// The records of a tap, one key per class as the rest of these stand-ins: what the compositor writes for its draws (the
// classes it taps: `tapped`). Keys are the same in every frame.
static VPModelTapDraw ClassRecord(uint32_t bit, uint8_t flags, uint64_t key = 1, uint32_t keyFlags = 0)
{
	VPModelTapDraw d;
	memset(&d, 0, sizeof(d));
	d.key.ib = bit * 1000u + key;
	d.key.vb = 77;
	d.key.t0 = 78;
	d.key.indexCount = 36;
	d.key.flags = keyFlags;
	d.cls = (uint8_t)(bit == VPMODE_CITIES ? VPMODEL_CLASS_BLOCK : VPMODEL_CLASS_INST);
	d.bits = (uint8_t)((flags & VPMTAP_DRAW_NOT_IN_SET) ? 0u : bit);
	d.flags = flags;
	return d;
}
static std::vector<VPModelTapDraw> ClassRecords(const ExeModel::Frame& f, uint32_t tapped)
{
	std::vector<VPModelTapDraw> r;
	for(uint32_t b : {(uint32_t)VPMODE_CITIES, (uint32_t)VPMODE_LANDMARKS})
	{
		if(!(tapped & b))
			continue;
		const uint32_t off = (f.latched & b) ? 0u : VPMTAP_DRAW_BIT_OFF;
		r.push_back(ClassRecord(b, (f.dropped & b)       ? (uint8_t)VPMTAP_DRAW_DROPPED
		                           : (f.held & b)        ? (uint8_t)VPMTAP_DRAW_HELD
		                           : (f.passedInSet & b) ? (uint8_t)VPMTAP_DRAW_BIT_OFF
		                                                 : (uint8_t)(VPMTAP_DRAW_NOT_IN_SET | off)));
	}
	return r;
}
static std::vector<uint8_t> TapImage(uint64_t seq, uint32_t present, uint32_t latched, uint32_t want, uint32_t boxFlags,
                                     const std::vector<VPModelTapDraw>& draws)
{
	std::vector<uint8_t> img(sizeof(VPModelTapFrame) + draws.size() * sizeof(VPModelTapDraw));
	VPModelTapFrame h;
	memset(&h, 0, sizeof(h));
	h.magic = VPSHELL_MODELTAP_MAGIC;
	h.version = VPSHELL_MODELTAP_VERSION;
	h.headerBytes = sizeof(h);
	h.drawBytes = sizeof(VPModelTapDraw);
	h.frameSeq = seq;
	h.presentCount = present;
	h.drawCount = (uint32_t)draws.size();
	h.drawOffset = sizeof(h);
	h.rowOffset = h.constOffset = h.targetOffset = h.imageBytes = (uint32_t)img.size();
	h.latchedBits = latched;
	h.wantBits = want;
	h.boxFlags = boxFlags;
	if(!draws.empty())
		memcpy(img.data() + sizeof(h), draws.data(), draws.size() * sizeof(VPModelTapDraw));
	h.fnv1a64 = VPModelHash64(img.data() + sizeof(h), img.size() - sizeof(h));
	memcpy(img.data(), &h, sizeof(h));
	return img;
}

// The layer's choice from tap C's flags for a class (drawsAtP): DROPPED and HELD records, and the passed ones in the set
// whose bit the server holds (R5); none of a class the EXE draws at P (ticket 5728)
static uint32_t LayerDraws(const ExeModel::Frame& tap, uint32_t ownBits, uint32_t ownExe)
{
	return (tap.dropped | tap.held | (tap.passedInSet & ownBits)) & ~ownExe;
}

// One class switched on, off and on again between single frames, lag 1. withRule = false: the rules as they were before
// ticket 5728 (the bit alone): the double frame of each direction. gap: frames between the switches. Out: the frames drawn
// by both and by neither at the switches on, and at the switches off.
struct RuleCount
{
	int bothOn = 0, bothOff = 0, neither = 0;
	ModelHandOver::Counters checked;
};
static RuleCount RunRule(bool withRule, int gap, uint32_t bit, int64_t idAhead = 0, int missLatchEvery = 0, int drawTwice = 0)
{
	RuleCount r;
	ModelHandOver h;
	ExeModel exe;
	uint32_t word = 0;            // the mode word
	ExeModel::Frame tap;          // tap P - 1
	tap.passedInSet = bit;
	std::vector<uint8_t> image = TapImage(1, 5000, tap.latched, bit, 0, ClassRecords(tap, bit));
	bool on = false;
	for(uint32_t P = 5001; P < 5001u + (uint32_t)(gap * 6 + 40); ++P)
	{
		const int k = (int)(P - 5001);
		if(k >= 10 && (k - 10) % gap == 0 && (k - 10) / gap < 6)   // between two frames: on, off, on, off, on, off
		{
			on = !on;
			h.begin(bit, on ? bit : 0u);
			if(!on)
				word &= ~bit;   // off: the bit first
		}
		// the server's frame P, from tap P - 1
		const uint32_t frameId = (uint32_t)(P + idAhead);
		uint32_t drawn = 0;
		for(int n = 0; n <= drawTwice; ++n)   // the same camera drawn again: the same answer
		{
			uint32_t ownBits = word, ownExe = 0;
			if(withRule)
			{
				const uint32_t d = h.serverDraws(frameId, word, P - 1, tap.latched);
				ownBits = d;
				ownExe = h.exeDraws(d);
				if(n == drawTwice)
					h.settle(d, word);
			}
			const uint32_t now = LayerDraws(tap, ownBits, ownExe) & bit;
			CHECK(n == 0 || now == drawn);
			drawn = now;
		}
		if(on)
			word |= bit;   // ready: the bit is set after the drawn frame
		// the EXE's frame P, then Present P: the tap is published, the word latched
		const ExeModel::Frame f = exe.frame(bit);
		if(f.drew & drawn & bit)
			(on ? r.bothOn : r.bothOff)++;
		if(!((f.drew | drawn) & bit))
			r.neither++;
		uint32_t drew = 0, from = 0;
		const std::vector<uint8_t> next = TapImage(P, P, f.latched, bit, 0, ClassRecords(f, bit));
		HandTap seen;
		if(h.drewAt(P, drew, from))
		{
			CHECK(from == P - 1);
			seen = ReadHandTap(next.data(), next.size(), image.data(), image.size(), true, drew, true);
		}
		image = next;
		const ModelHandOver::Said said = h.tap(P, seen);
		if(withRule)
			CHECK(said.both == (f.drew & drawn & bit) && said.neither == (bit & ~(f.drew | drawn)) && !said.empty && !said.fault);
		tap = f;
		exe.latched = word;
		if(!missLatchEvery || P % (uint32_t)missLatchEvery)
			h.latch(P, word);
		const uint32_t left = h.left();
		if(left)
			h.ended(left);
	}
	r.checked = h.counters();
	return r;
}

// Failing first: the two doubles of a switch under the rules before ticket 5728, none under the new one; a class known from
// an earlier switch is held again; the frame's id ahead of the Present; a missed latch sample; a camera drawn twice.
static void CaseLiveHandOverRule()
{
	for(uint32_t bit : {(uint32_t)VPMODE_CITIES, (uint32_t)VPMODE_LANDMARKS})
	{
		const RuleCount old = RunRule(false, 12, bit);
		CHECK(old.bothOn == 3);    // the double at each switch on (tap P - 1's records of the class passed, its bit set)
		CHECK(old.bothOff == 3);   // the double at each switch off (tap P - 1's records DROPPED, the latch clear)
		for(int gap = 1; gap <= 12; ++gap)   // gaps of 1 to 3: switched back before the hand-over ended
		{
			const RuleCount n = RunRule(true, gap, bit);
			CHECK(n.bothOn == 0 && n.bothOff == 0 && n.neither == 0);
			CHECK(n.checked.checked > 0 && n.checked.both == 0 && n.checked.neither == 0);
		}
		for(int64_t ahead = 1; ahead <= 3; ++ahead)
		{
			const RuleCount n = RunRule(true, 12, bit, ahead);
			CHECK(n.bothOn == 0 && n.bothOff == 0 && n.neither == 0 && n.checked.both == 0 && n.checked.neither == 0);
		}
		const RuleCount twice = RunRule(true, 12, bit, 0, 0, 1);
		CHECK(twice.bothOn == 0 && twice.bothOff == 0 && twice.neither == 0);
	}
	// the latch of P - 2 missed: the tap's header (the latch its frame obeyed) stands in for it
	{
		ModelHandOver h;
		h.begin(VPMODE_CITIES, VPMODE_CITIES);
		h.latch(100, 0);
		h.latch(102, VPMODE_CITIES);   // 101 (with the bit off) missed: frame 103 has the bit for the first time
		CHECK(h.serverDraws(103, VPMODE_CITIES, 102, 0) == 0);
		CHECK(h.serverDraws(103, VPMODE_CITIES, 102, VPMODE_CITIES) == VPMODE_CITIES);
	}
	// a sample between the compositor's two stores (latchedWord first, then latchedPresent) with the Present before not
	// sampled: the new word under the old number. Present 101's word was 0 and 102's has the bit; 101 is read as having it
	{
		ModelHandOver h;
		h.begin(VPMODE_CITIES, VPMODE_CITIES);
		h.latch(100, 0);
		h.latch(101, VPMODE_CITIES);   // torn
		h.latch(102, VPMODE_CITIES);
		CHECK(h.serverDraws(103, VPMODE_CITIES, 102, 0) == 0);   // held: the tap of 102 says what frame 102 obeyed: no double
		h.latch(103, VPMODE_CITIES);
		CHECK(h.serverDraws(104, VPMODE_CITIES, 103, VPMODE_CITIES) == VPMODE_CITIES);   // and no hole after it
		ModelHandOver o;   // off: 101 still had the bit, 102 lacks it
		o.begin(VPMODE_CITIES, VPMODE_CITIES);
		o.latch(99, VPMODE_CITIES);
		o.latch(100, VPMODE_CITIES);
		o.settle(o.serverDraws(101, VPMODE_CITIES, 100, VPMODE_CITIES), VPMODE_CITIES);
		o.begin(VPMODE_CITIES, 0);
		o.latch(101, 0);   // torn: frame 102 is already past its draw (the compositor is in Present 102)
		o.latch(102, 0);
		CHECK(o.serverDraws(103, 0, 102, VPMODE_CITIES) == 0);   // the EXE draws 103
	}
	// lag 0 (the server late, the tap of P itself there): its header says which latch P obeyed
	{
		ModelHandOver h;
		h.begin(VPMODE_CITIES, VPMODE_CITIES);
		h.latch(100, VPMODE_CITIES);
		h.latch(101, VPMODE_CITIES);
		CHECK(h.serverDraws(102, VPMODE_CITIES, 102, VPMODE_CITIES) == VPMODE_CITIES);
		CHECK(h.serverDraws(102, VPMODE_CITIES, 102, 0) == 0);
	}
	// the first reading of a Present holds, an older one is not taken
	{
		ModelHandOver h;
		h.begin(VPMODE_CITIES, VPMODE_CITIES);
		h.latch(100, VPMODE_CITIES);
		h.latch(101, VPMODE_CITIES);
		h.latch(101, 0);
		h.latch(99, 0);
		CHECK(h.serverDraws(102, VPMODE_CITIES, 101, VPMODE_CITIES) == VPMODE_CITIES);
	}
	// a leaving class: the latch may still take the word read before the bit was cleared; left after two Presents without it
	{
		ModelHandOver h;
		h.begin(VPMODE_CITIES, 0);
		h.latch(200, VPMODE_CITIES);
		h.latch(201, 0);
		CHECK(h.left() == 0 && h.leaving() == VPMODE_CITIES);
		h.latch(202, 0);
		CHECK(h.left() == 0);
		h.latch(203, 0);
		CHECK(h.left() == VPMODE_CITIES);
		h.ended(VPMODE_CITIES);
		CHECK(h.leaving() == 0 && h.switched() == VPMODE_CITIES && h.serverDraws(204, 0, 203, 0) == 0);
	}
}

// Without a switch the answers are the old ones, record for record: the mode bits as they are, nothing kept from the server
static void CaseLiveHandOverIdle()
{
	ModelHandOver h;
	uint32_t seed = 5728;
	for(uint32_t P = 1; P < 20000; ++P)
	{
		seed = seed * 1664525u + 1013904223u;
		const uint32_t word = (seed >> 8) & 6u, latched = (seed >> 12) & 6u;
		ExeModel::Frame tap;
		tap.dropped = (seed >> 16) & 6u;
		tap.held = (seed >> 20) & 6u & ~tap.dropped;
		tap.passedInSet = (seed >> 24) & 6u & ~(tap.dropped | tap.held);
		h.latch(P - 1, latched);
		const uint32_t d = h.serverDraws(P, word, P - 1, latched);
		CHECK(d == word && h.exeDraws(d) == 0);
		CHECK(LayerDraws(tap, d, h.exeDraws(d)) == LayerDraws(tap, word, 0));
		h.settle(d, word);
		uint32_t drew = 0, from = 0;
		CHECK(!h.drewAt(P, drew, from));   // nothing is compared, so the module reads no record
		CHECK(!h.tap(P, HandTap()).loud() && !h.active() && !h.left());
		if(g_fail)
			return;
	}
	CHECK(h.counters().checked == 0 && h.counters().unchecked == 0);
}

// The mode writer's live switch: the bit first, the other bit and its counters untouched, no fatal step because the start
// came late, no loss from the time both were off
static void CaseLiveModeSwitch()
{
	std::string why;
	ModeRig m(true, true);
	m.block.word = VPMODE_UNITS;
	m.loop(3, true, true, true, 16);
	CHECK(m.w.bits() == (VPMODE_CITIES | VPMODE_LANDMARKS) && m.block.word == (VPMODE_UNITS | VPMODE_CITIES | VPMODE_LANDMARKS));
	m.w.setOn(0, false, m.t);
	CHECK(m.block.word == (VPMODE_UNITS | VPMODE_LANDMARKS) && m.w.bits() == VPMODE_LANDMARKS && !m.w.on(0) && m.w.on(1));
	CHECK(m.w.phase(1) == ModelModeWriter::kLive && m.w.counters(1).sets == 1 && m.w.counters(1).losses == 0);
	m.loop(2000, false, true, true, 16);   // 32 s: the bounds of an option that is off do not run
	CHECK(!m.w.failed(why) && m.w.counters(0).losses == 0 && m.w.counters(0).installFatal == 0);
	// on again 32 s later, not ready for 20 s of drawn frames: no fatal step; then the bit
	m.w.setOn(0, true, m.t);
	CHECK(m.block.word == (VPMODE_UNITS | VPMODE_LANDMARKS) && m.w.phase(0) == ModelModeWriter::kStarting);
	m.frames(20000, false, true);
	CHECK(!m.w.failed(why) && m.w.phase(1) == ModelModeWriter::kLive);
	m.loop(2, true, true, true, 16);
	CHECK(m.block.word == (VPMODE_UNITS | VPMODE_CITIES | VPMODE_LANDMARKS));
	// a start that never gets ready still ends after its own bound
	m.w.setOn(0, false, m.t);
	m.w.setOn(0, true, m.t);
	m.frames(31000, false, true);
	CHECK(m.w.failed(why) && why.find("render_models_install_ms") != std::string::npos);

	// both off from the start, a block nobody claimed; on after a long time: no loss, the block is ours
	ModeRig n(false, false);
	CHECK(n.block.writerPid == 0);
	n.t += Ms(600000);
	n.w.setOn(1, true, n.t);
	CHECK(n.block.writerPid == 4242 && n.block.word == 0);
	n.loop(3, false, true, true, 16);
	CHECK(n.block.word == VPMODE_LANDMARKS && !n.w.on(0));
	n.w.setOn(1, false, n.t);
	n.t += Ms(600000);
	n.w.setOn(1, true, n.t);
	n.loop(3, false, true, true, 16);
	CHECK(n.block.word == VPMODE_LANDMARKS && n.w.counters(1).losses == 0 && !n.w.failed(why));
	// off in a loss: the hold ends with it, no fatal step
	n.loop(60, false, false, true, 16);
	CHECK(n.w.phase(1) == ModelModeWriter::kLost);
	n.w.setOn(1, false, n.t);
	n.loop(1000, false, false, true, 16);
	CHECK(!n.w.failed(why) && n.block.word == 0);
	n.w.setOn(1, false, n.t);   // nothing to do
	CHECK(n.w.phase(1) == ModelModeWriter::kOff);
}

// The store: a class switched off leaves nothing behind, the other class and the index stay
static void CaseLiveStoreForget()
{
	typedef CulledKeep<int> K;
	K k;
	KeepOptions o;
	k.configure(o);
	std::vector<K::Seen> seen;
	for(int i = 0; i < 40; ++i)
	{
		K::Seen s;
		s.id = (uint64_t)i + 1;
		s.x = 300.0f * (float)i;   // one cell (256 units) each
		s.bit = i % 4 == 3 ? ~0u : (i % 2 ? VPMODE_LANDMARKS : VPMODE_CITIES);
		s.payload = i;
		seen.push_back(s);
	}
	k.commit(100, seen);
	CHECK(k.size() == 40);
	const size_t cells = k.cellCount();
	k.forgetClasses(VPMODE_CITIES);
	CHECK(k.size() == 20 && k.cellCount() < cells);   // the landmarks and the entries of no class
	k.forgetClasses(VPMODE_CITIES);
	CHECK(k.size() == 20);
	k.commit(101, seen);   // switched on again: they come back with the tap
	CHECK(k.size() == 40 && k.cellCount() == cells);
	k.forgetClasses(VPMODE_CITIES | VPMODE_LANDMARKS);
	CHECK(k.size() == 10);
}

// ---- the module with a compositor and an EXE that follow their own rules, under exact lockstep ----
// The stand-in of the layer picks by the records' flags as drawsAtP does, when it takes the tap (the header's `dropped`
// words, which nothing else reads, carry the class's flags: 1 dropped, 2 held, 4 passed and in the set)
struct HandLayer : FakeLayer
{
	uint32_t picked = 0;        // the classes of the tap it holds that it will draw
	uint32_t drewNow = 0;       // what the last draw drew
	uint32_t forgotten = 0;     // the classes forgetClasses got
	int devices = 0;
	uint32_t kept = 0;          // instances the model store adds to the next scene passes
	// ticket 5774: the module's answers before each frame; word: the taps carry the compositor's word, so one taken under the
	// other answer is asked for again (retaken)
	std::vector<bool> nexts;
	bool word = false, next = true, takenNext = true;
	int retaken = 0;
	bool setNextFrame(bool n) override
	{
		nexts.push_back(n);
		next = n;
		if(!word || takenNext == n)
			return false;
		retaken++;
		return true;
	}
	c5r::Status setDevice(ID3D11Device* d) override
	{
		devices++;
		return FakeLayer::setDevice(d);
	}
	c5r::Status accept(const uint8_t* p, size_t n) override
	{
		const c5r::Status st = FakeLayer::accept(p, n);
		if(!st.ok())
			return st;
		VPModelTapFrame h;
		memcpy(&h, p, sizeof(h));
		ExeModel::Frame f;
		for(int i = 0; i < 2; ++i)
		{
			const uint32_t b = i ? VPMODE_LANDMARKS : VPMODE_CITIES;
			f.dropped |= (h.dropped[i] & 1) ? b : 0;
			f.held |= (h.dropped[i] & 2) ? b : 0;
			f.passedInSet |= (h.dropped[i] & 4) ? b : 0;
		}
		picked = LayerDraws(f, own.bits, own.exe);
		takenNext = next;
		return st;
	}
	void clearScene() override
	{
		FakeLayer::clearScene();
		picked = 0;
	}
	void forgetClasses(uint32_t bits) override { forgotten |= bits; }
	c5r::Status draw(ID3D11DeviceContext* c, int pass, ID3D11RenderTargetView* r, ID3D11DepthStencilView* d, uint32_t w, uint32_t h,
	                 const FrameTextures& ft, LayerDrawStats* st) override
	{
		if(pass == 0)
			drewNow = picked;
		const c5r::Status s = FakeLayer::draw(c, pass, r, d, w, h, ft, st);
		if(pass == 0 && st && s.ok())
			st->keptInst = kept;
		return s;
	}
};

struct LiveRig
{
	ProductCompositor pc;
	VPShellMode block;
	ExeModel exe;
	std::unique_ptr<ModelsScene> s;
	HandLayer* l = nullptr;
	ModelsOptions o;
	srvrender::FrameJobs* pool = nullptr;   // ticket 5708: the poll as a frame job; null: inline
	srvrender::ModelsPollJob job;
	uint32_t P = 1000;                      // the last Present
	int64_t idAhead = 0;                    // the frame id's distance from the Present that ends the frame
	uint32_t tapBits = 0, inSet = 0;        // the compositor's: what it taps in the next frame, the applied set's classes
	int64_t t = 0;
	bool route5728 = true;                  // false: the switch as before ticket 5728 (configure)
	bool noDraws = false;                   // the last frame: the EXE drew no model (a load's screen)
	int both = 0, neither = 0, frames = 0;
	uint32_t exeDrew = 0, serverDrew = 0;   // the last frame's
	// the compositor's one-second rule clears the latch in the next frame: before or after the EXE's draws, or in a frame in
	// which the EXE draws no model; cleared: the mark it leaves in that frame's tap (old: a compositor without the mark).
	// kNoWorld: no model either, but no clearing: the frame after a load's marked one
	enum Stall { kNoStall, kBeforeDraws, kAfterDraws, kNoDraws, kNoWorld };
	Stall stall = kNoStall;
	bool oldCompositor = false;
	uint32_t cleared = 0;

	LiveRig(uint32_t start, srvrender::FrameJobs* p = nullptr) : pool(p)
	{
		memset((void*)&block, 0, sizeof(block));
		pc.live = &block;
		o.cities = (start & VPMODE_CITIES) != 0;
		o.landmarks = (start & VPMODE_LANDMARKS) != 0;
		o.source = kModelsSourceExe;
		o.noFrameMs = 300;
		o.holdMs = 600;
		o.installMs = 5000;
		o.pairWaitMs = 0;
		s = MakeModelsScene();
		s->configure(o);
		s->attachMode(&block);
		l = new HandLayer();
		l->keys = {Info(1, KeyFamily::CityBlock, KeySource::CitySet, false),
		           Info(3, KeyFamily::Landmark, KeySource::LandmarkRow, false)};
		s->setLayer(std::unique_ptr<ModelLayer>(l));
		s->setDevice((ID3D11Device*)(uintptr_t)1);
		t = srvrender::Qpc();
	}
	~LiveRig()
	{
		if(job.inFlight())
			job.join(*pool, srvrender::ModelsPollJob::kAtOther);
	}
	void target(uint32_t bits)
	{
		o.cities = (bits & VPMODE_CITIES) != 0;
		o.landmarks = (bits & VPMODE_LANDMARKS) != 0;
		if(job.inFlight())   // Scene::configureModels joins the poll's job before it enters the module (5708)
			job.join(*pool, srvrender::ModelsPollJob::kAtOther);
		if(route5728)
			s->configureLive(o, t);
		else
		{
			s->configure(o);
			s->attachMode(&block);
		}
	}
	void readSet()   // the compositor applies the set: the classes its keys have
	{
		pc.readSet();
		if(pc.ctl->setGenerationApplied != pc.ctl->setGeneration || !pc.ctl->setGeneration || !pc.isLive())
			return;
		wchar_t n[96];
		_snwprintf_s(n, _countof(n), _TRUNCATE, VPSHELL_MODELSET_FMT, pc.pid);
		HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, n);
		const uint8_t* v = h ? (const uint8_t*)MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0) : nullptr;
		if(v)
		{
			VPModelSetHeader sh;
			memcpy(&sh, v, sizeof(sh));
			inSet = 0;
			for(uint32_t i = 0; i < sh.keyCount; ++i)
			{
				VPModelSetKey k;
				memcpy(&k, v + sh.keyOffset + (size_t)i * sizeof(k), sizeof(k));
				inSet |= k.bits;
			}
			UnmapViewOfFile(v);
		}
		if(h)
			CloseHandle(h);
	}
	void poll()
	{
		s->setExePid(pc.pid);
		s->setDatabase(L"C:\\nowhere\\db.db", 1);
		ModelsScene* m = s.get();
		const int64_t q = t;
		if(pool)
			job.fork(*pool, [m, q]() { return m->poll(q); });
		else
			m->poll(q);
	}
	// One frame. atJob: a switch made while the poll's job is in flight (or right after the inline poll)
	void frame(int atJob = -1)
	{
		t += srvrender::QpcFreq() * 16 / 1000;
		const uint32_t now = P + 1;
		poll();
		if(atJob >= 0)
			target((uint32_t)atJob);
		if(job.inFlight())
			job.join(*pool, srvrender::ModelsPollJob::kAtBegin);
		s->beginFrame((int64_t)now + idAhead);
		l->drewNow = 0;
		FrameTextures ft;
		s->drawScene(nullptr, (ID3D11RenderTargetView*)(uintptr_t)1, nullptr, 64, 64, ft);
		s->frameDone(t);
		serverDrew = l->drewNow;
		// the EXE's frame, then its Present: the set, the tap's publication, the latch (the word, then the Present)
		cleared = 0;
		const bool clears = stall != kNoStall && stall != kNoWorld;
		if(clears)
		{
			cleared = exe.latched;
			if(stall == kBeforeDraws)
				exe.latched = 0;
		}
		ExeModel::Frame f = exe.frame(inSet);
		noDraws = stall == kNoDraws || stall == kNoWorld;
		if(noDraws)
		{
			f = ExeModel::Frame();
			f.latched = exe.latched;
			exe.droppableLast = 0;   // no key was seen in this frame
		}
		if(clears)
			f.latched = 0;   // what the header says: the latch at the Present
		stall = kNoStall;
		exeDrew = f.drew;
		frames++;
		both += (exeDrew & serverDrew) != 0 ? 1 : 0;
		neither += !noDraws && (ExeModel::kBoth & ~(exeDrew | serverDrew)) != 0 ? 1 : 0;
		P = now;
		readSet();
		if(tapBits)
			publish(f);
		const bool live = pc.isLive();
		exe.latched = live ? (block.word & ExeModel::kBoth) : 0u;
		tapBits = exe.latched | (live ? pc.ctl->wantBits : 0u);
		block.latchedWord = live ? block.word : 0u;
		block.latchedPresent = P;
	}
	void publish(const ExeModel::Frame& f)
	{
		const uint64_t n = pc.seq + 1;
		std::vector<uint8_t> img = TapImage(n, P, f.latched, tapBits, oldCompositor ? 0u : cleared << VPMTAP_LATCH_CLEARED_SHIFT,
		                                    noDraws ? std::vector<VPModelTapDraw>() : ClassRecords(f, tapBits));
		VPModelTapFrame h;
		memcpy(&h, img.data(), sizeof(h));
		h.setGeneration = pc.ctl->setGenerationApplied;
		for(int i = 0; i < 2; ++i)
		{
			const uint32_t b = i ? VPMODE_LANDMARKS : VPMODE_CITIES;
			h.dropped[i] = (f.dropped & b) ? 1u : (f.held & b) ? 2u : (f.passedInSet & tapBits & b) ? 4u : 0u;
		}
		memcpy(img.data(), &h, sizeof(h));
		const uint32_t slot = (uint32_t)(n % VPSHELL_MODELTAP_SLOTS);
		memcpy(pc.data + (size_t)slot * pc.slotBytes, img.data(), img.size());
		pc.ctl->seq++;
		pc.ctl->frameSeq = n;
		pc.ctl->slot = slot;
		pc.ctl->frameBytes = (uint32_t)img.size();
		pc.ctl->fnv1a64 = h.fnv1a64;
		pc.ctl->seq++;
		pc.seq = n;
	}
	void run(int n)
	{
		for(int i = 0; i < n; ++i)
			frame();
	}
	// frames until the server draws exactly `bits` and the EXE the rest (the layer's open needs real time)
	bool settle(uint32_t bits, int maxFrames = 400)
	{
		for(int i = 0; i < maxFrames; ++i)
		{
			frame();
			if(serverDrew == bits && exeDrew == (ExeModel::kBoth & ~bits) && (s->counters().layerOpen || !bits))
				return true;
			if(!s->counters().layerOpen)
				Sleep(1);
		}
		return false;
	}
	bool ok()
	{
		std::string why;
		if(s->failed(why))
			printf("  failed: %s\n", why.c_str());
		return !s->failed(why);
	}
};

// Each option alone and both together 0-1-0-1 in one process, from every start value: no frame drawn by both or neither,
// the renderer made once, the tap work of a class ended with it
static void RunLiveSwitches(srvrender::FrameJobs* pool, bool atJob)
{
	const uint32_t C = VPMODE_CITIES, L = VPMODE_LANDMARKS;
	for(uint32_t start : {0u, C, L, C | L})
		for(uint32_t toggled : {C, L, C | L})
			for(int64_t ahead = 0; ahead < 2; ++ahead)
			{
				LiveRig r(start, pool);
				r.idAhead = ahead;
				CHECK(r.settle(start));
				r.run(30);
				r.both = r.neither = 0;   // a start's first frames are not a switch's (today's rule, unchanged)
				uint32_t want = start;
				for(int k = 0; k < 4; ++k)
				{
					want ^= toggled;
					if(atJob)
						r.frame((int)want);
					else
						r.target(want);
					CHECK(r.settle(want));
					r.run(40);
					CHECK(r.serverDrew == want && r.block.word == want && r.s->modeBits() == want);
					CHECK(r.pc.ctl->wantBits == want);   // the tap work of a class that went has ended
					CHECK((r.l->forgotten & want & toggled) == 0);
					if(toggled & ~want)
						CHECK((r.l->forgotten & toggled) == (toggled & ~want));
					r.l->forgotten = 0;
				}
				const ModelsCounters c = r.s->counters();
				if(r.both || r.neither || c.handBoth || c.handNeither)
					printf("  start 0x%X toggled 0x%X ahead %lld: both %d neither %d (the module's own: %lld, %lld)\n", start, toggled,
					       (long long)ahead, r.both, r.neither, (long long)c.handBoth, (long long)c.handNeither);
				CHECK(r.both == 0 && r.neither == 0);
				CHECK(c.handBoth == 0 && c.handNeither == 0 && c.handChecked > 0 && c.liveSwitches == 4);
				CHECK(r.l->opens == 1 && r.l->devices == 1);   // the layer opened once, its renderer made once
				CHECK(r.ok());
				if(g_fail)
					return;
			}
}

static void CaseLiveSceneSwitch() { RunLiveSwitches(nullptr, false); }

// Failing first: the route a live switch took before ticket 5728 (configure). Off: the word keeps the bit, so the EXE goes on
// dropping a class the server no longer draws. Also the module told nothing: a switch is a frame without the class.
static void CaseLiveSceneSwitchBefore()
{
	for(uint32_t bit : {(uint32_t)VPMODE_CITIES, (uint32_t)VPMODE_LANDMARKS})
	{
		LiveRig r(bit);
		CHECK(r.settle(bit));
		r.run(30);
		r.both = r.neither = 0;
		r.route5728 = false;
		r.target(0);
		r.run(40);
		CHECK(r.neither > 0);
	}
}

// Switched back and forth every 1 to 6 frames, before a hand-over has ended, then at rest
static void CaseLiveSceneQuick()
{
	const uint32_t both = VPMODE_CITIES | VPMODE_LANDMARKS;
	for(int gap = 0; gap <= 6; ++gap)
	{
		LiveRig r(both);
		CHECK(r.settle(both));
		r.run(30);
		r.both = r.neither = 0;
		uint32_t seed = 91u + (uint32_t)gap;
		for(int k = 0; k < 60; ++k)
		{
			seed = seed * 1664525u + 1013904223u;
			r.target((seed >> 16) & both);
			r.run(gap);
		}
		r.target(both);
		CHECK(r.settle(both));
		r.target(0);
		CHECK(r.settle(0));
		r.run(20);
		const ModelsCounters c = r.s->counters();
		if(r.both || r.neither)
			printf("  gap %d: both %d neither %d\n", gap, r.both, r.neither);
		CHECK(r.both == 0 && r.neither == 0 && c.handBoth == 0 && c.handNeither == 0);
		CHECK(r.pc.ctl->wantBits == 0 && r.block.word == 0 && r.ok() && r.l->devices == 1);
	}
}

// Ticket 5708: the poll as a frame job. A switch while the job is in flight, and between two frames; and the same with the
// job off
static void CaseLiveScenePollJob()
{
	srvrender::FrameJobs pool;
	srvrender::FrameJobs::Options o;
	o.workers = 2;
	std::string why;
	CHECK(pool.start(o, why));
	RunLiveSwitches(&pool, true);
	RunLiveSwitches(&pool, false);
	RunLiveSwitches(nullptr, true);
	pool.stop();
}

// Without a switch the module does what it did: the layer is told the mode bits and no class to leave out, no tap is taken
// twice, nothing is counted; and with the bits settled after a switch the same again
static void CaseLiveSceneNoSwitch()
{
	const uint32_t both = VPMODE_CITIES | VPMODE_LANDMARKS;
	LiveRig r(both);
	CHECK(r.settle(both));
	for(int i = 0; i < 100; ++i)
	{
		const int a = r.l->accepts;
		r.frame();
		CHECK(r.l->own.exe == 0 && r.l->own.off == 0 && r.l->own.bits == both && r.l->accepts == a + 1);
	}
	ModelsCounters c = r.s->counters();
	CHECK(c.liveSwitches == 0 && c.handChecked == 0 && c.handUnchecked == 0);
	char line[2048] = {};
	r.s->storeLine(line, sizeof(line));
	CHECK(!strstr(line, " live switches="));
	// the model store alone changed live: the mode writer is not started again (the word keeps its bits, nothing is lost)
	const uint32_t changes = r.block.changes;
	r.o.store = !r.o.store;
	r.target(both);
	r.run(30);
	CHECK(r.block.changes == changes && r.block.word == both && r.s->counters().liveSwitches == 0 && r.l->keep.store == r.o.store);
	r.target(VPMODE_CITIES);
	CHECK(r.settle(VPMODE_CITIES));
	r.target(both);
	CHECK(r.settle(both));
	r.run(5);
	for(int i = 0; i < 50; ++i)
	{
		const int a = r.l->accepts;
		r.frame();
		CHECK(r.l->own.exe == 0 && r.l->own.off == 0 && r.l->own.bits == both && r.l->accepts == a + 1);
	}
	r.s->storeLine(line, sizeof(line));
	CHECK(strstr(line, " live switches=2") && strstr(line, " both=0 neither=0"));
	printf("  %s\n", strstr(line, " live ") ? strstr(line, " live ") : "");
}

// A load in the middle of a hand-over: the bits go as at any load, nothing fails, the options asked for come
static void CaseLiveSceneLoad()
{
	const uint32_t both = VPMODE_CITIES | VPMODE_LANDMARKS;
	for(int at = 0; at < 4; ++at)
	{
		LiveRig r(VPMODE_CITIES);
		CHECK(r.settle(VPMODE_CITIES));
		r.target(VPMODE_LANDMARKS);
		r.run(at);
		r.s->onLoadBegin(r.t);
		CHECK(r.settle(VPMODE_LANDMARKS));
		r.target(both);
		r.run(at);
		r.s->onLoadBegin(r.t);
		CHECK(r.settle(both));
		r.target(0);
		r.run(at);
		r.s->onLoadBegin(r.t);
		CHECK(r.settle(0) && r.ok());
		r.run(10);
		CHECK(r.pc.ctl->wantBits == 0 && r.l->devices == 1);
	}
}

// ---- what the check says of a frame (SLOT 5728 of 2026-12-18: 17 class-frames called doubles in 9 frames, every draw dropped) ----

// The rules before, from the latch in the headers of the taps of P and P - 1
static uint32_t BothByLatch(uint32_t drew, uint32_t latched, uint32_t was) { return drew & ~(latched & was) & ExeModel::kBoth; }
static uint32_t NeitherByLatch(uint32_t drew, uint32_t latched, uint32_t was) { return ~drew & latched & was & ExeModel::kBoth; }

// A hand-over that is over, both classes the server's, in lockstep: the tap of each frame as the case names it
struct CheckRig
{
	static const uint32_t kC = VPMODE_CITIES, kL = VPMODE_LANDMARKS, kCL = kC | kL;
	ModelHandOver h;
	uint32_t P = 100, was = kCL;
	std::vector<uint8_t> image;
	bool r5 = true;
	bool stored = false;                       // the model store adds instances to the next frames
	bool word = false;                         // ticket 5774: the taps have the compositor's word, the frames are drawn by it
	ModelHandOver::Said said;                  // the last frame's
	uint32_t bothByLatch = 0, neitherByLatch = 0;
	ModelHandOver::Counters add;               // what the last frame added
	CheckRig()
	{
		h.begin(kCL, kCL);
		h.latch(98, kCL);
		h.latch(99, kCL);
		for(int i = 0; i < 4; ++i)
			good();
		CHECK(h.switched() == 0 && h.active() && h.counters().both == 0 && h.counters().checked > 0);
	}
	static std::vector<VPModelTapDraw> Dropped()
	{
		return {ClassRecord(kC, VPMTAP_DRAW_DROPPED), ClassRecord(kC, VPMTAP_DRAW_DROPPED, 2), ClassRecord(kL, VPMTAP_DRAW_DROPPED)};
	}
	void good() { frame(kCL, Dropped()); }
	// One frame: the server draws the classes `own` from the last tap, then the tap of this frame comes
	void frame(uint32_t latched, const std::vector<VPModelTapDraw>& records, uint32_t cleared = 0, uint32_t own = kCL)
	{
		h.settle(h.serverDraws(P, own, P - 1, was), own);
		if(stored)
			h.storeDrew();
		const std::vector<uint8_t> next = TapImage(P, P, latched, kCL, (cleared << VPMTAP_LATCH_CLEARED_SHIFT) | (word ? VPMTAP_RULE_NEXT : 0u), records);
		uint32_t drew = 0, from = 0;
		CHECK(h.drewAt(P, drew, from) && from == P - 1);
		const bool known = !image.empty();
		const ModelHandOver::Counters b = h.counters();
		said = h.tap(P, ReadHandTap(next.data(), next.size(), known ? image.data() : nullptr, image.size(), known, drew, r5, word));
		const ModelHandOver::Counters& a = h.counters();
		add.checked = a.checked - b.checked;
		add.both = a.both - b.both;
		add.neither = a.neither - b.neither;
		add.unchecked = a.unchecked - b.unchecked;
		add.latchCleared = a.latchCleared - b.latchCleared;
		add.classAbsent = a.classAbsent - b.classAbsent;
		add.empty = a.empty - b.empty;
		add.held = a.held - b.held;
		add.unhashed = a.unhashed - b.unhashed;
		add.unset = a.unset - b.unset;
		add.unlatched = a.unlatched - b.unlatched;
		add.cpu = a.cpu - b.cpu;
		add.fault = a.fault - b.fault;
		add.joined = a.joined - b.joined;
		bothByLatch = BothByLatch(drew, latched, was);
		neitherByLatch = NeitherByLatch(drew, latched, was);
		image = next;
		was = latched;
		h.latch(P, kCL);   // the Present latches the word again
		++P;
	}
	// the class-frames the last frame added: compared, drawn by both, by neither, marked, without a record of the class, empty
	bool frames(int64_t checked, int64_t both, int64_t neither, int64_t cleared, int64_t absent, int64_t empty) const
	{
		return add.checked == checked && add.both == both && add.neither == neither && add.latchCleared == cleared &&
		       add.classAbsent == absent && add.empty == empty && add.unchecked == 0;
	}
	// and the records the EXE drew of models the server did not draw, by reason
	bool others(int64_t held, int64_t unhashed, int64_t unset, int64_t unlatched, int64_t cpu, int64_t fault) const
	{
		return add.held == held && add.unhashed == unhashed && add.unset == unset && add.unlatched == unlatched && add.cpu == cpu &&
		       add.fault == fault;
	}
	bool noOthers() const { return others(0, 0, 0, 0, 0, 0) && add.joined == 0; }
};

static void CaseLiveCheckRecords()
{
	const uint32_t C = CheckRig::kC, L = CheckRig::kL, CL = CheckRig::kCL;
	const uint8_t D = VPMTAP_DRAW_DROPPED, H = VPMTAP_DRAW_HELD, OFF = VPMTAP_DRAW_BIT_OFF, NOSET = VPMTAP_DRAW_NOT_IN_SET;
	const uint8_t NOHASH = (uint8_t)(VPMTAP_DRAW_NOT_IN_SET | VPMTAP_DRAW_UNHASHED);   // no hash: no key, so in no set
	typedef std::vector<VPModelTapDraw> Recs;
	// a real double: the latch held, one record of three without the flag, its model in the tap the server drew from
	{
		CheckRig r;
		r.frame(CL, Recs{ClassRecord(C, D), ClassRecord(C, 0, 2), ClassRecord(L, D)});
		CHECK(r.said.both == C && r.said.loud() && r.frames(2, 1, 0, 0, 0, 0) && r.noOthers());
		CHECK(r.bothByLatch == 0);   // the rule before did not see it
		r.good();
		CHECK(!r.said.loud() && r.frames(2, 0, 0, 0, 0, 0));
	}
	// the one-second rule cleared the latch before the draws: the EXE drew, and held every key in the frame after
	{
		CheckRig r;
		r.frame(0, Recs{ClassRecord(C, OFF), ClassRecord(C, OFF, 2), ClassRecord(L, OFF)}, CL);
		CHECK(r.said.both == CL && r.frames(2, 2, 0, 0, 0, 0) && r.noOthers());
		r.frame(CL, Recs{ClassRecord(C, H), ClassRecord(C, H, 2), ClassRecord(L, H)});
		CHECK(r.said.both == CL && r.frames(2, 2, 0, 0, 0, 0) && r.noOthers());
		r.good();
		CHECK(!r.said.loud());
	}
	// FAILS FIRST (frames 14765 and 14766): cleared after the draws, every record DROPPED; the frame after it. The same from a
	// compositor without the mark
	for(uint32_t mark : {CL, 0u})
	{
		CheckRig r;
		r.frame(0, CheckRig::Dropped(), mark);
		CHECK(r.bothByLatch == CL);
		CHECK(!r.said.loud() && r.frames(2, 0, 0, 0, 0, 0));
		r.good();
		CHECK(r.bothByLatch == CL);
		CHECK(!r.said.loud() && r.frames(2, 0, 0, 0, 0, 0));
	}
	// FAILS FIRST: a hole in such a frame, and in the one after a stall: the latch in the headers says nothing of it
	{
		CheckRig r;
		r.frame(0, CheckRig::Dropped(), CL, 0);   // the server draws neither class
		CHECK(r.neitherByLatch == 0);
		CHECK(r.said.neither == CL && r.said.loud() && r.frames(2, 0, 2, 0, 0, 0));
		r.frame(CL, CheckRig::Dropped(), 0, L);
		CHECK(r.neitherByLatch == 0);
		CHECK(r.said.neither == C && r.frames(2, 0, 1, 0, 0, 0));
		r.frame(CL, Recs{ClassRecord(C, D), ClassRecord(C, NOSET, 7), ClassRecord(L, D)}, 0, L);   // one model dropped is enough
		CHECK(r.neitherByLatch == C && r.said.neither == C && r.frames(2, 0, 1, 0, 0, 0));
	}
	// the server draws nothing and the EXE everything: good, and nothing to count
	{
		CheckRig r;
		r.frame(0, Recs{ClassRecord(C, OFF), ClassRecord(L, OFF)}, 0, 0);
		CHECK(!r.said.loud() && r.frames(2, 0, 0, 0, 0, 0) && r.noOthers());
	}
	// FAILS FIRST (frame 9829, a load): no record and the compositor's mark: its own count; the frame after it has the keys HELD
	{
		CheckRig r;
		r.frame(0, Recs(), CL);
		CHECK(r.bothByLatch == CL);
		CHECK(!r.said.loud() && r.said.cleared == CL && r.frames(0, 0, 0, 2, 0, 0));
		r.frame(CL, Recs{ClassRecord(C, H), ClassRecord(C, H, 2), ClassRecord(L, H)});
		CHECK(r.bothByLatch == CL);
		CHECK(!r.said.loud() && r.frames(2, 0, 0, 0, 0, 0) && r.others(3, 0, 0, 0, 0, 0));
	}
	// no record and no mark: a fault, with the latch or without; with the mark of one class, the other's
	for(uint32_t latched : {0u, CL})
	{
		CheckRig r;
		r.frame(latched, Recs());
		CHECK(r.said.empty == CL && r.said.loud() && r.frames(0, 0, 0, 0, 0, 2));
	}
	{
		CheckRig r;
		r.frame(0, Recs(), C);
		CHECK(r.said.empty == L && r.said.cleared == C && r.frames(0, 0, 0, 1, 0, 1));
		CheckRig s;   // no fault where the server draws nothing: a class just wanted, its first draws passed without a record
		s.frame(0, Recs(), 0, 0);
		CHECK(!s.said.loud() && s.frames(0, 0, 0, 0, 2, 0));
		CheckRig t;   // the mark excuses no record the EXE drew; the class without a record is counted as that
		t.frame(0, Recs{ClassRecord(L, OFF)}, CL);
		CHECK(t.said.both == L && t.frames(1, 1, 0, 0, 1, 0));
		CheckRig u;   // no city in view
		u.frame(CL, Recs{ClassRecord(L, D)});
		CHECK(!u.said.loud() && u.frames(1, 0, 0, 0, 1, 0));
	}
	// FAILS FIRST (frames 11260 and 11261, a load): a marked empty tap, then empty ones without the mark while there is no world
	// yet: the server drew from an empty tap, so it drew nothing
	{
		CheckRig r;
		r.frame(0, Recs(), CL);
		CHECK(!r.said.loud() && r.frames(0, 0, 0, 2, 0, 0));
		for(int i = 0; i < 2; ++i)
		{
			r.frame(CL, Recs());
			CHECK(!r.said.loud() && r.said.empty == 0 && r.frames(0, 0, 0, 0, 2, 0));
		}
		r.stored = true;   // the store added something to such a frame: models without a world, a fault
		r.frame(CL, Recs());
		CHECK(r.said.empty == CL && r.said.loud() && r.frames(0, 0, 0, 0, 0, 2));
		r.stored = false;
		r.frame(CL, Recs());
		CHECK(!r.said.loud() && r.frames(0, 0, 0, 0, 2, 0));
	}
	// an empty tap whose source tap has a record the server draws, per class: a fault of that class only
	{
		CheckRig r;
		r.frame(CL, Recs{ClassRecord(L, D), ClassRecord(C, NOSET, 7), ClassRecord(C, NOHASH, 8)});   // of the city nothing the server draws
		r.frame(CL, Recs());
		CHECK(r.said.empty == L && r.said.loud() && r.frames(0, 0, 0, 0, 1, 1));
		CheckRig s;   // the source tap not at hand: in doubt a fault, as before
		s.image.clear();
		s.frame(CL, Recs());
		CHECK(s.said.empty == CL && s.frames(0, 0, 0, 0, 0, 2));
	}
	// a draw the EXE kept of a model the server did not draw: each reason by itself is no fault
	{
		struct Reason
		{
			VPModelTapDraw d;
			int at;
		};
		for(const Reason& q : {Reason{ClassRecord(L, H, 9), 0}, Reason{ClassRecord(L, NOHASH, 9), 1}, Reason{ClassRecord(L, NOSET, 9), 2},
		                       Reason{ClassRecord(L, OFF, 9), 3}, Reason{ClassRecord(L, 0, 9, VPMKEY_INDEX32), 4}, Reason{ClassRecord(L, 0, 9), 5}})
		{
			CheckRig r;
			Recs recs = CheckRig::Dropped();
			recs.push_back(q.d);
			r.frame(CL, recs);
			CHECK(r.said.both == 0 && r.frames(2, 0, 0, 0, 0, 0));
			CHECK(r.others(q.at == 0, q.at == 1, q.at == 2, q.at == 3, q.at == 4, q.at == 5));
			CHECK(r.said.loud() == (q.at == 5) && r.said.fault == (q.at == 5 ? 1u : 0u));   // none of them: the fault
		}
		CheckRig r;   // the fault also where the server draws nothing of the class
		r.frame(CL, Recs{ClassRecord(C, 0), ClassRecord(L, D)}, 0, L);
		CHECK(r.said.fault == 1u && r.said.neither == 0 && r.said.both == 0);
	}
	// a key that went out of the set: the server still drew the record of the tap before
	{
		CheckRig r;
		r.frame(CL, Recs{ClassRecord(C, D), ClassRecord(C, NOSET, 2), ClassRecord(L, D)});
		CHECK(r.said.both == C && r.frames(2, 1, 0, 0, 0, 0));
	}
	// a key that joins the set: R5 draws the passed record of the tap before while the compositor holds the key for a frame.
	// FAILS FIRST (frame 1228 of SLOT 5728's second run): a double of its own name, older than the ticket, not LOUD
	for(bool r5 : {true, false})
	{
		CheckRig r;
		r.r5 = r5;
		r.frame(CL, Recs{ClassRecord(C, D), ClassRecord(C, NOSET, 7)});
		CHECK(r.said.both == 0 && r.others(0, 0, 1, 0, 0, 0));
		r.frame(CL, Recs{ClassRecord(C, D), ClassRecord(C, H, 7)});
		CHECK(r.said.both == 0 && !r.said.loud() && r.add.joined == (r5 ? 1 : 0) && r.others(r5 ? 0 : 1, 0, 0, 0, 0, 0));
		CHECK(r.frames(1, 0, 0, 0, 1, 0));
	}
	// and only that: not HELD at P; in the set at P - 1; passed by the latch at P - 1 (a class's switch); two records of the key at
	// P - 1 of which one is another case; a true double beside it
	{
		struct Near
		{
			Recs before, now;
			int64_t joined;
		};
		for(const Near& q : {Near{Recs{ClassRecord(C, NOSET, 7)}, Recs{ClassRecord(C, 0, 7)}, 0},
		                     Near{Recs{ClassRecord(C, 0, 7)}, Recs{ClassRecord(C, H, 7)}, 0},
		                     Near{Recs{ClassRecord(C, D, 7)}, Recs{ClassRecord(C, H, 7)}, 0},
		                     Near{Recs{ClassRecord(C, (uint8_t)(NOSET | OFF), 7)}, Recs{ClassRecord(C, H, 7)}, 0},
		                     Near{Recs{ClassRecord(C, NOSET, 7), ClassRecord(C, D, 7)}, Recs{ClassRecord(C, H, 7)}, 0},
		                     Near{Recs{ClassRecord(C, NOSET, 7), ClassRecord(C, D, 2)}, Recs{ClassRecord(C, H, 7), ClassRecord(C, 0, 2)}, 1}})
		{
			CheckRig r;
			r.frame(CL, q.before);
			r.frame(CL, q.now);
			CHECK(r.said.both == C && r.said.loud() && r.add.joined == q.joined && r.frames(1, 1, 0, 0, 1, 0));
		}
	}
	// an animated part that joins: without a set it had no class, so the latch passed it too
	{
		VPModelTapDraw s = ClassRecord(L, (uint8_t)(NOSET | OFF), 3);
		s.cls = VPMODEL_CLASS_SKINNED;
		s.bits = 0;
		CheckRig r;
		r.frame(CL, Recs{s});
		s.flags = H;
		s.bits = (uint8_t)L;
		r.frame(CL, Recs{s});
		CHECK(r.said.both == 0 && !r.said.loud() && r.add.joined == 1);
	}
	// a CPU-built mesh whose buffer is missing: R5 leaves it to the EXE (ticket 0845), but not in the frame it went missing
	{
		CheckRig r;
		r.frame(CL, Recs{ClassRecord(C, D, 5, VPMKEY_INDEX32)});
		r.frame(CL, Recs{ClassRecord(C, 0, 5, VPMKEY_INDEX32)});
		CHECK(r.said.both == C);
		r.frame(CL, Recs{ClassRecord(C, 0, 5, VPMKEY_INDEX32)});
		CHECK(r.said.both == 0 && r.others(0, 0, 0, 0, 1, 0));
	}
	// an animated part has its class from the set; the tap the frame was drawn from not at hand: every record of a key in the set
	{
		VPModelTapDraw s = ClassRecord(L, D, 3);
		s.cls = VPMODEL_CLASS_SKINNED;
		CheckRig r;
		r.frame(CL, Recs{s});
		s.flags = 0;
		r.frame(CL, Recs{s});
		CHECK(r.said.both == L);
		r.image.clear();
		r.frame(CL, Recs{ClassRecord(C, NOSET, 7), ClassRecord(L, H, 9)});
		CHECK(r.said.both == L && r.others(0, 0, 1, 0, 0, 0));
	}
	// a draw table outside the image is no record
	{
		std::vector<uint8_t> img = TapImage(1, 1, 0, CL, 0, CheckRig::Dropped());
		uint32_t bad = 4000000000u;
		memcpy(img.data() + offsetof(VPModelTapFrame, drawCount), &bad, sizeof(bad));
		CHECK(!ReadHandTap(img.data(), img.size(), nullptr, 0, false, CL, true).records);
		CHECK(!ReadHandTap(img.data(), 20, nullptr, 0, false, CL, true).records);
	}
}

// The same through the module: its tap, its history, its lines, with a compositor that clears its latch after one second
static void CaseLiveCheckScene()
{
	const uint32_t both = VPMODE_CITIES | VPMODE_LANDMARKS;
	struct Want
	{
		LiveRig::Stall stall;
		bool old;
		int64_t both, cleared, empty;   // class-frames
		int doubles;                    // frames drawn by both in truth
	};
	for(const Want& w : {Want{LiveRig::kAfterDraws, false, 0, 0, 0, 0}, Want{LiveRig::kAfterDraws, true, 0, 0, 0, 0},
	                     Want{LiveRig::kNoDraws, false, 0, 2, 0, 0}, Want{LiveRig::kNoDraws, true, 0, 0, 2, 0},
	                     Want{LiveRig::kBeforeDraws, false, 4, 0, 0, 2}})
	{
		LiveRig r(0);
		CHECK(r.settle(0));
		r.target(both);
		CHECK(r.settle(both));
		r.run(20);
		const ModelsCounters a = r.s->counters();
		CHECK(a.handBoth == 0 && a.handNeither == 0 && a.handLatchCleared == 0 && a.handEmpty == 0 && a.handFault == 0 && r.both == 0);
		r.oldCompositor = w.old;
		r.stall = w.stall;
		r.run(10);
		const ModelsCounters c = r.s->counters();
		if(c.handBoth != w.both || c.handLatchCleared != w.cleared || c.handEmpty != w.empty || r.both != w.doubles)
			printf("  stall %d old %d: both %lld cleared %lld empty %lld, in truth %d frames\n", (int)w.stall, w.old ? 1 : 0,
			       (long long)c.handBoth, (long long)c.handLatchCleared, (long long)c.handEmpty, r.both);
		CHECK(c.handBoth == w.both && c.handLatchCleared == w.cleared && c.handEmpty == w.empty && r.both == w.doubles);
		CHECK(c.handNeither == 0 && c.handFault == 0 && c.handUnchecked == a.handUnchecked && r.ok());
		char line[2048] = {}, want[96];
		r.s->storeLine(line, sizeof(line));
		sprintf_s(want, " both=%lld neither=0 ", (long long)w.both);
		CHECK(strstr(line, want) != nullptr);
		sprintf_s(want, " latch_cleared=%lld class_absent=", (long long)w.cleared);
		CHECK(strstr(line, want) != nullptr);
		sprintf_s(want, " empty=%lld other_held=", (long long)w.empty);
		CHECK(strstr(line, want) != nullptr);
		CHECK(strstr(line, " other_fault=0 joined_set=0") != nullptr);
	}
	// a load: the marked frame, then frames without a world and without the mark (FAILS FIRST); the store adds to one: a fault
	for(uint32_t kept : {0u, 3u})
	{
		LiveRig r(0);
		CHECK(r.settle(0));
		r.target(both);
		CHECK(r.settle(both));
		r.run(20);
		const ModelsCounters a = r.s->counters();
		r.stall = LiveRig::kNoDraws;
		r.frame();
		r.l->kept = kept;
		r.stall = LiveRig::kNoWorld;
		r.frame();
		r.l->kept = 0;
		r.run(10);
		const ModelsCounters c = r.s->counters();
		CHECK(c.handLatchCleared - a.handLatchCleared == 2 && c.handEmpty - a.handEmpty == (kept ? 2 : 0));
		CHECK(c.handClassAbsent - a.handClassAbsent == (kept ? 0 : 2) && c.handBoth == a.handBoth && c.handJoined == a.handJoined);
		CHECK(c.handNeither == a.handNeither && c.handFault == a.handFault && r.ok());
	}
}

// TapObeyed: the header's latch; with the compositor's mark also a class of which a draw was dropped or held before the clearing
static void CaseLiveTapObeyed()
{
	const uint32_t C = VPMODE_CITIES, L = VPMODE_LANDMARKS, CL = C | L;
	const uint8_t D = VPMTAP_DRAW_DROPPED, H = VPMTAP_DRAW_HELD, OFF = VPMTAP_DRAW_BIT_OFF;
	typedef std::vector<VPModelTapDraw> Recs;
	// [&]: MSVC (the ASan build) does not take CL as a constant in here (C3493)
	const auto obeyed = [&](uint32_t latched, uint32_t cleared, const Recs& recs) {
		const std::vector<uint8_t> img = TapImage(1, 1, latched, CL, cleared << VPMTAP_LATCH_CLEARED_SHIFT, recs);
		return TapObeyed(img.data(), img.size());
	};
	const Recs dropped{ClassRecord(C, D), ClassRecord(L, D)};
	CHECK(obeyed(CL, 0, dropped) == CL && obeyed(L, 0, dropped) == L && obeyed(0, 0, dropped) == 0);   // no mark: the header
	CHECK(obeyed(0, CL, dropped) == CL && obeyed(0, L, dropped) == L && obeyed(C, L, dropped) == CL);
	CHECK(obeyed(0, CL, Recs{ClassRecord(C, H), ClassRecord(L, OFF)}) == C);
	CHECK(obeyed(0, CL, Recs{ClassRecord(L, OFF), ClassRecord(L, D, 2)}) == L);   // cleared between two draws: one dropped is enough
	CHECK(obeyed(0, CL, Recs{ClassRecord(C, OFF), ClassRecord(L, OFF)}) == 0);    // cleared before the draws
	CHECK(obeyed(0, CL, Recs()) == 0 && TapObeyed(nullptr, 0) == 0);
}

// The one-second rule inside a hand-over. The header's latch is 0 for a frame the EXE stood still in after its draws, but the
// compositor goes by the keys: droppable in that frame, they are dropped in the next. Taken from the header alone (a compositor
// without the mark: FAILS FIRST) the class is drawn by nobody for one frame, when the stall is in the frame before a switch off, or in
// the first latched frame of a switch on. With the mark TapObeyed answers: no hole in any of the seven places, and no
// double that was not there without it: the one double is 0040's own, with and without the mark.
static void CaseLiveHandOverStall()
{
	const uint32_t L = VPMODE_LANDMARKS;
	enum When { kFrameBefore, kSameFrame, kFirstLatched };
	struct Want
	{
		bool on;
		When when;
		LiveRig::Stall stall;
		int both, holesOld;   // frames; holesOld: drawn by neither under a compositor without the mark
	};
	for(bool old : {true, false})
	for(const Want& w : {Want{false, kFrameBefore, LiveRig::kAfterDraws, 0, 1}, Want{true, kFirstLatched, LiveRig::kAfterDraws, 0, 1},
	                     Want{false, kSameFrame, LiveRig::kAfterDraws, 0, 0}, Want{true, kSameFrame, LiveRig::kAfterDraws, 0, 0},
	                     Want{true, kFrameBefore, LiveRig::kAfterDraws, 0, 0}, Want{true, kFirstLatched, LiveRig::kBeforeDraws, 0, 0},
	                     Want{false, kSameFrame, LiveRig::kBeforeDraws, 1, 0}})   // 0040's trade: the EXE draws what was the server's
	{
		const int holes = old ? w.holesOld : 0;
		LiveRig r(w.on ? 0u : L);
		r.oldCompositor = old;
		CHECK(r.settle(w.on ? 0u : L));
		r.run(5);
		const int both = r.both, neither = r.neither;
		if(w.when == kFrameBefore)
		{
			r.stall = w.stall;
			r.frame();
		}
		r.target(w.on ? L : 0u);
		if(w.when == kSameFrame)
			r.stall = w.stall;
		for(int i = 0; w.when == kFirstLatched && i < 400 && !(r.exe.latched & L); ++i)
		{
			r.frame();
			if(!r.s->counters().layerOpen)
				Sleep(1);
		}
		if(w.when == kFirstLatched)
		{
			CHECK((r.exe.latched & L) != 0);   // the next frame is the first one that obeys the bit
			r.stall = w.stall;
		}
		r.frame();
		CHECK(r.settle(w.on ? L : 0u));
		r.run(5);
		const ModelsCounters c = r.s->counters();
		if(r.both - both != w.both || r.neither - neither != holes)
			printf("  old %d on %d when %d stall %d: both %d neither %d\n", old ? 1 : 0, w.on ? 1 : 0, (int)w.when, (int)w.stall, r.both - both, r.neither - neither);
		CHECK(r.both - both == w.both && r.neither - neither == holes);
		CHECK(c.handBoth == w.both && c.handNeither == holes && c.handFault == 0 && c.handEmpty == 0);   // the check sees each
		CHECK(r.ok());
	}
}
