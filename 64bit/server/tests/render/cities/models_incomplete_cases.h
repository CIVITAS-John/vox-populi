// models_incomplete_cases.h - ticket 5979: a tap without a landmark box whose frame lost a draw (VPMTAP_BOX_INCOMPLETE without
// VPMTAP_BOX_VALID). Included by models_test.cpp after models_live_cases.h (TapImage). That the compositor writes such a tap:
// shell/tests/test_model_filter.py, test_a_lost_draw_marks_a_tap_without_a_box.
#pragma once

// The store: two such taps that lack an instance inside the camera's box remove nothing and the instance is still drawn; two
// without the loss remove it. With and without the other bits that say nothing about the box.
static void CaseStoreNoBoxIncomplete()
{
	const KeepOptions so = StoreKeepOptions(true, true, 120, kStoreRefuteTapsDefault, 0);
	CHECK(so.refuteTaps == 2);
	float vp[16];
	KeepCam(0.0f, vp);
	const float ix = CullGroundBox(vp).x0 + 50.0f;
	const int16_t none[2][4] = {};
	for(uint32_t other : {0u, VPMTAP_RULE_NEXT, VPMTAP_RULE_NEXT | VPMTAP_LATCH_CLEARED_LANDMARKS})
		for(int lost = 0; lost < 2; ++lost)
		{
			const auto tap = [&](int64_t present) {
				KeepTap t = StoreTap(present);
				KeepTapBox(t, other | (lost ? VPMTAP_BOX_INCOMPLETE : 0u), 0, none);
				CHECK(!t.boxExact && t.boxViews == 0 && t.evidence == !lost);
				return t;
			};
			TestKeep k;
			k.configure(so);
			StoreCommit(k, StoreTap(100), {1}, 0.0f, {StoreSeen(1, ix, 0.0f, 0.0f, 11, VPMODE_LANDMARKS)});
			StoreCommit(k, tap(101), {}, 0.0f, {});
			StoreCommit(k, tap(102), {}, 0.0f, {});
			KeepStats st;
			const size_t drawn = StoreSelect(k, tap(102), {}, 0.0f, 0.0f, &st).size();
			if(lost)
				CHECK(k.has(1) && k.removed() == 0 && k.exactCounters().noEvidence == 2 && drawn == 1 && st.absent == 1);
			else
				CHECK(k.size() == 0 && k.removed() == 1 && k.exactCounters().noEvidence == 0 && drawn == 0);
		}
}

// The module's count: ` incomplete=` on the store's line counts every accepted tap with the mark, with a box or without one;
// ` box taps=` only those with a box.
static void CaseSceneNoBoxIncomplete()
{
	ProductCompositor pc;
	VPShellMode block;
	FakeLayer* l = nullptr;
	std::unique_ptr<ModelsScene> s = NewScene(true, true, &l, &block);
	uint32_t flags = VPMTAP_RULE_NEXT;
	pc.image = [&](uint64_t n) { return TapImage(n, (uint32_t)(1000 + n), 0, VPMODE_CITIES | VPMODE_LANDMARKS, flags, {}); };
	s->setExePid(pc.pid);
	s->setDatabase(L"db", 1);
	SceneLoop(*s, &pc, 20);
	const ModelsCounters c0 = s->counters();
	CHECK(c0.framesAccepted > 0 && c0.framesRefused == 0 && c0.boxTaps == 0 && c0.boxIncomplete == 0);
	const struct
	{
		uint32_t flags;
		int loops;
		int64_t taps, incomplete;   // the counts after them
	} steps[] = {{VPMTAP_BOX_INCOMPLETE, 3, 0, 3},
	             {VPMTAP_RULE_NEXT | VPMTAP_BOX_INCOMPLETE, 2, 0, 5},
	             {VPMTAP_RULE_NEXT, 4, 0, 5},
	             {VPMTAP_BOX_VALID | VPMTAP_BOX_INCOMPLETE, 2, 2, 7},
	             {VPMTAP_BOX_VALID, 1, 3, 7}};
	int64_t accepted = c0.framesAccepted;
	for(const auto& p : steps)
	{
		flags = p.flags;
		SceneLoop(*s, &pc, p.loops);
		const ModelsCounters c = s->counters();
		accepted += p.loops;
		if(c.boxTaps != p.taps || c.boxIncomplete != p.incomplete || (int64_t)c.framesAccepted != accepted)
			printf("  flags 0x%X: box taps %lld, incomplete %lld, accepted %lld (want %lld, %lld, %lld)\n", p.flags, (long long)c.boxTaps,
			       (long long)c.boxIncomplete, (long long)c.framesAccepted, (long long)p.taps, (long long)p.incomplete, (long long)accepted);
		CHECK(c.boxTaps == p.taps && c.boxIncomplete == p.incomplete && (int64_t)c.framesAccepted == accepted);
	}
	char line[4096] = {};
	s->storeLine(line, sizeof(line));
	CHECK(strstr(line, " box taps=3 exact=0 patched=0 sweep=0 incomplete=7 multi=0") != nullptr);
}
