// srv_latch_ring.h - the compositor's latch of the mode word (VPShellMode latchedWord, latchedPresent) as the server samples
// it, for the hand-over of a drawing pass switched in a running game (epic 5671). Header only. Taken out of
// landmarks/srv_model_r5.h (ticket 5728) by ticket 5730: the models' and the units' hand-over use the same samples.
// research/06-tooling-and-workflows/live-options.md 6.2.
//
// The compositor writes a latch at each Present; it rules the EXE's draws of the frame after it. Certain while a frame is
// drawn is therefore the newest latch older than the frame (before()).
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdint.h>

#include "shell_shared.h"

namespace srvrender {

class LatchRing
{
public:
	struct Latch
	{
		uint32_t present = 0, word = 0;
	};
	// A sample (any time; the same Present twice is one latch, the first reading holds). False: not a newer latch.
	bool add(uint32_t present, uint32_t word)
	{
		if(m_n && (int32_t)(present - newest().present) <= 0)
			return false;
		Latch l;
		l.present = present;
		l.word = word;
		m_latch[m_n++ % kLatches] = l;
		return true;
	}
	bool empty() const { return m_n == 0; }
	const Latch& newest() const { return m_latch[(m_n - 1u) % kLatches]; }   // not while empty()
	// The newest latch written before Present `present`; null: none was sampled
	const Latch* before(uint32_t present) const
	{
		for(uint32_t k = 0; k < kLatches && k < m_n; ++k)
		{
			const Latch& l = m_latch[(m_n - 1u - k) % kLatches];
			if((int32_t)(present - l.present) > 0)
				return &l;
		}
		return nullptr;
	}

private:
	static const uint32_t kLatches = 16;
	Latch m_latch[kLatches];
	uint32_t m_n = 0;
};

// A sample of the compositor's latch. It writes latchedWord, then latchedPresent: a pair whose Present did not move while
// the word was read twice is one latch. False: the pair moved in each of four readings.
inline bool ReadLatch(const VPShellMode* block, uint32_t& present, uint32_t& word)
{
	for(int k = 0; k < 4; ++k)
	{
		const uint32_t p0 = block->latchedPresent;
		MemoryBarrier();
		const uint32_t w0 = block->latchedWord;
		MemoryBarrier();
		const uint32_t p1 = block->latchedPresent, w1 = block->latchedWord;
		if(p0 == p1 && w0 == w1)
		{
			present = p0;
			word = w0;
			return true;
		}
		YieldProcessor();
	}
	return false;
}

}  // namespace srvrender
