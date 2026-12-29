// models_next_cases.h - ticket 5774: the compositor's word for the next frame (shell_model_tap.h VPMTAP_RULE_NEXT,
// VPMTAP_DRAW_EXE_NEXT; srv_model_r5.h TapRule, ServerDrawsNext). Included by models_test.cpp after models_live_cases.h (its
// rigs). The compositor's side and both sides' picture: shell/tests/test_model_filter.py (the stand-in asks this same header).
#pragma once

// Every flag byte, the header bit, the frame the word is for
static void CaseNextWordFlags()
{
	CHECK(VPMTAP_DRAW_EXE_NEXT == 0x40u && VPMTAP_RULE_NEXT == 0x400u);   // the .mtap form
	for(unsigned f = 0; f < 256; ++f)   // whatever else the record says
		CHECK(ServerDrawsNext((uint8_t)f) == ((f & (0x40u | 0x10u)) == 0));
	CHECK(TapRule(VPMTAP_RULE_NEXT, true) && TapRule(0xFFFFFFFFu, true));
	CHECK(!TapRule(VPMTAP_RULE_NEXT, false) && !TapRule(0xFFFFFFFFu & ~VPMTAP_RULE_NEXT, true) && !TapRule(0, true));
	// the bit says nothing to the header's other readers (5728's clearing mark, 0792's box)
	CHECK(VPMTAP_LATCH_CLEARED(VPMTAP_RULE_NEXT) == 0);
	const int16_t b[2][4] = {};
	KeepTap t;
	KeepTapBox(t, VPMTAP_RULE_NEXT, 0, b);
	CHECK(!t.boxExact && t.evidence);
	// the frame check's choice: the record's own word under the rule, 0789's and 0845's without it
	for(unsigned f = 0; f < 256; ++f)
		for(int inSet = 0; inSet < 2; ++inSet)
			for(int r5 = 0; r5 < 2; ++r5)
			{
				CHECK(ServerDrewRecord((uint8_t)f, 0, inSet != 0, r5 != 0, true) == ServerDrawsNext((uint8_t)f));
				const bool old = (f & 0x21u) || (r5 && inSet && !(f & 0x10u));
				CHECK(ServerDrewRecord((uint8_t)f, 0, inSet != 0, r5 != 0, false) == old);
			}
	// the CPU-built mesh of 0845's model (its section entry freed at frame 3, back at 7), now by the word: a frame without the
	// entry is not droppable, so its record is the EXE's. The frame of the freeing stays the one double
	const std::vector<int> e = {1, 1, 1, 0, 0, 0, 0, 1, 1, 1};
	int twice = 0, none = 0, frame = -1;
	for(size_t p = 1; p < e.size(); ++p)
	{
		const uint8_t c = (uint8_t)(e[p - 1] ? 0 : VPMTAP_DRAW_EXE_NEXT);      // ExeDrawsNext: droppable at P - 1
		const bool exe = !e[p] || !e[p - 1], server = ServerDrawsNext(c);   // passed for want of the entry, or held
		twice += exe && server ? 1 : 0;
		none += !exe && !server ? 1 : 0;
		frame = exe && server ? (int)p : frame;
	}
	CHECK(twice == 1 && frame == 3 && none == 0);
}

// The store under the word: an instance the rules would keep is left when the tap does not name its key as the server's
// (re-entry, absent, and asked only for those)
static void CaseNextWordStore()
{
	const KeepOptions so = StoreKeepOptions(true, true, 120, kStoreRefuteTapsDefault, 0);
	float c0[16], c100[16], c200[16];
	KeepCam(0.0f, c0);
	KeepCam(100.0f, c100);
	KeepCam(200.0f, c200);
	const GroundBox a = CullGroundBox(c0);
	TestKeep k;
	k.configure(so);
	// instance 1 at the left of camera 0 (out of camera 200's box), instance 2 in every box
	StoreCommit(k, StoreTap(100), {1, 2}, 0.0f, {StoreSeen(1, a.x0 + 50.0f, 0.0f, 0.0f, 11), StoreSeen(2, 0.0f, 0.0f, 0.0f, 22)});
	for(int named = 0; named < 2; ++named)   // the key of payload 11 / 22: the EXE's, then the server's
	{
		int asked = 0;
		const auto servers = [&](const TestKeep::Entry&) {
			asked++;
			return named != 0;
		};
		std::vector<const TestKeep::Entry*> out;
		KeepStats st;
		// 1 comes back into view (held: 2)
		k.select(StoreTap(101), {2}, c200, c100, 0.0f, out, &st, servers);
		CHECK(out.size() == (size_t)named && asked == 1 && (int)st.leftToExe == 1 - named && (int)st.reentry == named &&
		      (int)st.kept == named && st.candidates >= 1);
		// 2 is lacked by a tap whose box holds it (a lost record, or a key out of the tap)
		asked = 0;
		k.select(StoreTap(101), {1}, c0, c0, 0.0f, out, &st, servers);
		CHECK(out.size() == (size_t)named && asked == 1 && (int)st.leftToExe == 1 - named && (int)st.absent == named);
		// a cut tap has no word (the layer answers true then); asked for both
		asked = 0;
		k.select(StoreTap(101, false), {}, c0, c0, 0.0f, out, &st, servers);
		CHECK(out.size() == (size_t)(2 * named) && asked == 2 && (int)st.cut == 2 * named);
	}
	// the form without the question keeps as before
	std::vector<const TestKeep::Entry*> out;
	k.select(StoreTap(101), {1}, c0, c0, 0.0f, out, nullptr);
	CHECK(out.size() == 1);
}

// The module tells the layer before each frame whether the tap's word is for it: never in the first frame after a start, a
// load, a new device or a live switch, never for an older tap (a skipped one, a frame id ahead); the tap taken under the
// other answer is accepted again.
static void CaseNextWordScene()
{
	const uint32_t C = VPMODE_CITIES, both = VPMODE_CITIES | VPMODE_LANDMARKS;
	LiveRig r(C);
	r.l->word = true;
	CHECK(r.settle(C));
	CHECK(!r.l->nexts.empty() && !r.l->nexts[0]);
	r.both = 0;   // a start's first frames: this layer picks by the old rules
	const auto frames = [&](const char* want, const char* what) {
		r.l->nexts.clear();
		std::string got;
		const size_t n = strlen(want);
		for(size_t i = 0; i < n; ++i)
		{
			const size_t had = r.l->nexts.size();
			r.frame();
			got += r.l->nexts.size() == had ? '-' : r.l->nexts.back() ? '1' : '0';
		}
		if(r.both)
			printf("  %s: %d frames drawn by both so far\n", what, r.both);
		if(got != want)
			printf("  %s: %s, want %s\n", what, got.c_str(), want);
		CHECK(got == want);
	};
	CHECK(r.l->nexts.size() >= 2);
	frames("1111", "steady");
	// a live switch, on and off
	r.target(both);
	frames("0111", "switch on");
	CHECK(r.settle(both));
	r.target(C);
	frames("0111", "switch off");
	CHECK(r.settle(C));
	// a load: no tap yet in its first frame
	r.s->onLoadBegin(r.t);
	{
		r.l->nexts.clear();
		CHECK(r.settle(C));
		CHECK(!r.l->nexts.empty() && !r.l->nexts[0]);
		for(size_t i = 1; i < r.l->nexts.size(); ++i)
			CHECK(r.l->nexts[i]);
	}
	// a new device
	r.s->setDevice(nullptr);
	r.s->setDevice((ID3D11Device*)(uintptr_t)1);
	frames("0111", "new device");
	// the frame's id one ahead of its Present (a camera published twice), then in step again: an older tap by the ids
	const int before = r.l->retaken;
	r.idAhead = 1;
	frames("00", "ahead");
	r.idAhead = 0;
	frames("11", "in step");
	CHECK(r.l->retaken >= before + 2);   // taken again under "not next", and again under "next"
	// a frame without its Present's number (no camera stamp): not known whose next frame it is
	const int put = r.l->retaken;
	r.idAhead = -(int64_t)(r.P + 1);
	frames("0", "no number");
	CHECK(r.l->retaken == put + 1 && !r.l->takenNext);
	r.idAhead = 0;
	frames("11", "a number again");
	const ModelsCounters c = r.s->counters();
	CHECK(c.nextFrames > 0 && c.nextOldRule >= 7);
	char line[4096] = {};
	r.s->storeLine(line, sizeof(line));
	CHECK(strstr(line, " word frames=") != nullptr && strstr(line, " left recs=0 stored=0") != nullptr);
	CHECK(r.ok() && r.both == 0);
}

// 5728's frame check under the word: no false alarm for a record the server left, and no laxer on a real double
static void CaseNextWordCheck()
{
	const uint32_t C = CheckRig::kC, L = CheckRig::kL, CL = CheckRig::kCL;
	const uint8_t D = VPMTAP_DRAW_DROPPED, H = VPMTAP_DRAW_HELD, N = VPMTAP_DRAW_NOT_IN_SET, X = VPMTAP_DRAW_EXE_NEXT;
	const auto keep = [&](uint8_t second) {   // the other models of the frame, and the one in question (a city, key 2)
		return std::vector<VPModelTapDraw>{ClassRecord(C, D), ClassRecord(C, second, 2), ClassRecord(L, D)};
	};
	struct Q
	{
		const char* what;
		uint8_t was, now;   // the record at P - 1 and at P
		bool word;          // frame P drawn under the word
		int64_t both, joined, held, unset;
	};
	const Q qs[] = {
	    // a key that leaves the set
	    {"leaves, left to the game", (uint8_t)(D | X), (uint8_t)(N | X), true, 0, 0, 0, 1},
	    {"leaves, the rules before", D, (uint8_t)(N | X), false, 1, 0, 0, 0},
	    // a key that joins it
	    {"joins, left to the game", (uint8_t)(N | X), H, true, 0, 0, 1, 0},
	    {"joins, the rules before", N, H, false, 0, 1, 0, 0},
	    {"joins, the word is for another frame", (uint8_t)(N | X), H, false, 0, 1, 0, 0},
	    // real doubles: the compositor named the key as the server's and the game drew it
	    {"named and held", D, H, true, 1, 0, 0, 0},
	    {"named and passed", H, 0, true, 1, 0, 0, 0},
	    {"named and not in the set", D, (uint8_t)(N | X), true, 1, 0, 0, 0},
	    {"a joining key named too early", N, H, true, 1, 0, 0, 0},   // a double, not 5728's "joined" any more
	};
	for(const Q& q : qs)
	{
		CheckRig r;
		r.word = q.word;
		r.good();
		r.frame(CL, keep(q.was));
		r.frame(CL, keep(q.now));
		const bool ok = r.add.both == q.both && r.add.joined == q.joined && r.add.held == q.held && r.add.unset == q.unset &&
		                r.add.neither == 0 && r.add.fault == 0 && r.said.loud() == (q.both != 0) && r.said.both == (q.both ? C : 0u);
		if(!ok)
			printf("  %s: both %lld joined %lld held %lld unset %lld\n", q.what, (long long)r.add.both, (long long)r.add.joined,
			       (long long)r.add.held, (long long)r.add.unset);
		CHECK(ok);
	}
}
