// models_bad_draw_case.h - ticket 5857: every published frame holds one city mesh draw that does not fit, for longer than the
// hold: the bits stay live and the game is not ended, and the draw's key is never one the layer draws. The stand-in layer's
// accept() is the real layer's order on the real resolvers (c5render: readTap, resolve, resolveCpu; this case links the
// library). Included by models_test.cpp after ProductCompositor, SceneLoop and NewScene. Before 5857 each arm's frames were
// refused and the hold ended the game (on oldpc 2026-12-19 14:54:41 to 14:56:03).
#pragma once
#include "c5r/gamefs/gamefiles.h"
#include "c5r/landmarks/cpumesh.h"
#include "c5r/landmarks/tap.h"

struct ResolvingLayer : FakeLayer
{
	c5r::landmarks::ModelLibrary lib;
	c5r::gamefs::GameFiles files;
	c5r::landmarks::WireIndex index{lib, files};
	c5r::landmarks::CpuMeshStore store;
	c5r::landmarks::ModelScene scene;
	c5r::landmarks::CpuResolveReport rep;
	uint32_t badKeys = 0, goodFrames = 0;   // items of a key that does not fit; frames whose good wall became an item
	c5r::Status resolveFrame(const uint8_t* p, size_t n)
	{
		c5r::landmarks::TapFrame f;
		C5R_TRY(c5r::landmarks::readTap(p, n, f));
		c5r::landmarks::ResolveReport rr;
		C5R_TRY(c5r::landmarks::resolve(index, lib, f, scene, &rr));
		return c5r::landmarks::resolveCpu(store, index, f, scene, &rep);
	}
	c5r::Status accept(const uint8_t* p, size_t n) override
	{
		accepts++;
		const c5r::Status st = resolveFrame(p, n);
		if(!st.ok())
			return st;
		memcpy(&lastPresent, p + offsetof(VPModelTapFrame, presentCount), sizeof(lastPresent));
		for(const c5r::landmarks::CpuDrawItem& it : scene.cpuItems)
		{
			goodFrames += it.tapDraw == 0 ? 1u : 0u;
			badKeys += !it.key.indexCount || (uint64_t)it.key.startIndex + it.key.indexCount > 30 ? 1u : 0u;
		}
		return st;
	}
};

static void CaseSceneBadDrawNoHold()
{
	using namespace c5r::landmarks;
	std::vector<uint8_t> ix(30 * 4), wall(12 * 32), bridge(12 * 20);
	for(uint32_t i = 0; i < 30; ++i)
	{
		const uint32_t v = i % 7;
		memcpy(ix.data() + i * 4, &v, 4);
	}
	for(size_t i = 0; i < wall.size(); ++i)
		wall[i] = (uint8_t)(i * 31 + 7);
	for(size_t i = 0; i < bridge.size(); ++i)
		bridge[i] = (uint8_t)(i * 13 + 5);
	const uint64_t hi = geometryHash(GeomKind::Index32, ix.data(), ix.size());
	const uint64_t hw = geometryHash(GeomKind::Vertex, wall.data(), wall.size());
	const uint64_t hb = geometryHash(GeomKind::Vertex, bridge.data(), bridge.size());
	// draw 0 a good wall; draw 1 a bridge made bad in the written image, as the compositor would write it
	TapFrame f;
	f.targets.push_back(TapTarget{256, 256, 1, 28, 256, 256, 1});
	f.rows.resize(12);
	for(int i = 0; i < 2; ++i)
	{
		TapDraw d;
		d.material = i ? Material::Single : Material::Blocks;
		d.key = WireKey{hi, i ? hb : hw, 0, 0, 0, 30, 0, kWireIndex32};
		d.instanceCount = 1;
		d.instRow = i ? 4 : 0;
		d.instRows = 4;
		f.draws.push_back(d);
	}
	const char* const arms[] = {"range past the index buffer", "0 indices", "32-byte vertices on the single programs", "two instances"};
	for(int arm = 0; arm < 4; ++arm)
	{
		ProductCompositor pc;
		VPShellMode block;
		FakeLayer* fake = nullptr;
		std::unique_ptr<ModelsScene> s = NewScene(true, true, &fake, &block);
		ResolvingLayer* l = new ResolvingLayer();
		l->keys = fake->keys;
		s->setLayer(std::unique_ptr<ModelLayer>(l));
		s->setDevice((ID3D11Device*)(uintptr_t)1);
		CHECK(l->store.add(GeomKind::Index32, hi, 4, ix.data(), ix.size()).ok() && l->store.add(GeomKind::Vertex, hw, 32, wall.data(), wall.size()).ok() &&
		      l->store.add(GeomKind::Vertex, hb, 20, bridge.data(), bridge.size()).ok());
		bool bad = false;   // good frames until the bits are live: the hold acts on a loss, as in play
		pc.image = [&](uint64_t seq) {
			f.frameSeq = seq;
			std::vector<uint8_t> img;
			CHECK(writeTap(f, img).ok());
			VPModelTapFrame h;
			memcpy(&h, img.data(), sizeof(h));
			VPModelTapDraw d;
			uint8_t* const at = img.data() + h.drawOffset + sizeof(d);
			memcpy(&d, at, sizeof(d));
			if(!bad)
				return img;
			if(arm == 0)
				d.key.indexCount = 31;
			else if(arm == 1)
				d.key.indexCount = 0;
			else if(arm == 2)
				d.key.vb = hw;
			else
				d.instanceCount = 2;
			memcpy(at, &d, sizeof(d));
			h.fnv1a64 = VPModelHash64(img.data() + h.headerBytes, img.size() - h.headerBytes);
			memcpy(img.data(), &h, sizeof(h));
			return img;
		};
		s->setExePid(pc.pid);
		s->setDatabase(L"C:\\nowhere\\db.db", 1);
		std::string why;
		for(int i = 0; i < 300 && block.word != (VPMODE_CITIES | VPMODE_LANDMARKS); ++i)
			SceneLoop(*s, &pc, 1);
		CHECK(block.word == (VPMODE_CITIES | VPMODE_LANDMARKS) && l->scene.cpuItems.size() == 2);
		bad = true;
		// 2 s of bad frames: past the 300 ms without a frame and the 600 ms hold (NewScene's bounds)
		for(const int64_t t0 = srvrender::Qpc(); srvrender::QpcToMs(srvrender::Qpc() - t0) < 2000.0;)
			SceneLoop(*s, &pc, 1);
		const ModelsCounters c = s->counters();
		printf("  %s: accepted %llu refused %llu word %u good %u bad keys %u failed %d\n", arms[arm], (unsigned long long)c.framesAccepted,
		       (unsigned long long)c.framesRefused, block.word, l->goodFrames, l->badKeys, s->failed(why) ? 1 : 0);
		if(s->failed(why))
			printf("  %s\n", why.c_str());
		CHECK(!s->failed(why));
		CHECK(c.framesRefused == 0 && c.framesAccepted > 50 && c.drawnFrames > 50);
		CHECK(block.word == (VPMODE_CITIES | VPMODE_LANDMARKS) && s->modeBits() == block.word);
		CHECK(l->goodFrames >= c.framesAccepted && l->badKeys == 0);   // the good wall in every frame, the bad draw's key in none
		CHECK(l->scene.cpuItems.size() == (arm == 3 ? 2u : 1u) && l->rep.badRange == (arm == 0 ? 1u : 0u) && l->rep.badStride == (arm == 2 ? 1u : 0u));
	}
}
