// srv_model_store_note.h - when the model store's bridging at a still camera (ticket 0789, R3) is LOUD (ticket 5976).
// Header only, included by the layer (srv_model_layer_c5r.cpp, noteStore) and by
// server/tests/render/landmarks/store_note_test.cpp (no device). Written 2026-12-22 for this repository
// (GPL-3.0-or-later); research/05-graphics-composition/model-store.md 4b.
//
// The store draws an instance the drawn tap lacks inside its box for one tap more (CulledKeep's rule (f); the second
// complete tap that lacks it removes it). The game takes models away all the time (a new road mesh, a pillage, a switched
// option), so ONE such frame says nothing, and the store cannot tell it from a tap that lost the instance. What a normal
// game does not do is go on: so nothing here knows of redraws, loads or jumps, it only counts.
//   lasts: more than kLasts still frames with absent instances in a row. A frame without any ends the row; a frame of a
//          moving camera with some neither ends it nor counts. At the load the row is long, because INCOMPLETE taps are no
//          evidence and remove nothing: up to 13 frames in a second, 30 INCOMPLETE taps in one sweep (0792).
//   often: more than kOften rows begun within kOftenMs: a tap that loses instances again and again for a frame (every
//          3.7 s or faster). The most seen in a normal minute was 13 frames, all of one load.
//   cut:   a cut tap (rule (g)) at a still camera is LOUD at once: no redraw makes one, the compositor ran out of room.
// Everything else is a plain line. Each kind of line comes at most every kEveryMs; the totals count every frame.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace srvmodels {

class StoreNote
{
public:
	static constexpr uint32_t kLasts = 60;        // frames: 2 s at 30 a second, 0.4 s at 144
	static constexpr uint32_t kOften = 16;        // rows
	static constexpr double kOftenMs = 60000.0;
	static constexpr double kEveryMs = 10000.0;

	// One drawn frame of a pass: the instances the store drew because the tap lacked them (absent) or was cut (cut), whether
	// the frame's camera is the tap's, and the time. Returns the line to write (RNote) or "".
	std::string frame(const char* pass, uint32_t absent, uint32_t cut, bool sameCamera, double nowMs)
	{
		const bool any = absent || cut;
		if(any)
			m_bridged++;
		if(!any)
			m_row = 0;
		if(!any || !sameCamera)
			return std::string();
		m_still++;
		if(cut)   // the tap holds nothing to go by: the row neither ends nor grows
			return say(kCut, "LOUD: ", pass, absent, cut, ": the tap was cut", nowMs);
		bool often = false;
		if(++m_row == 1)
		{
			double& slot = m_begun[m_rows % kOften];   // the row begun kOften rows ago
			often = m_rows >= kOften && nowMs - slot <= kOftenMs;
			slot = nowMs;
			m_rows++;
		}
		if(m_row > kLasts)
			return say(kLastsLine, "LOUD: ", pass, absent, cut, ": it goes on, " + std::to_string(m_row) + " still frames in a row",
			           nowMs);
		if(often)
			return say(kOftenLine, "LOUD: ", pass, absent, cut,
			           ": it comes again and again, over " + std::to_string(kOften) + " times in a minute", nowMs);
		return say(kPlain, "", pass, absent, cut, ": normal for a few frames when the game takes models away or loads", nowMs);
	}
	uint64_t still() const { return m_still; }       // frames bridged at a still camera
	uint64_t bridged() const { return m_bridged; }   // frames bridged

private:
	enum Kind { kPlain, kLastsLine, kOftenLine, kCut, kKinds };
	std::string say(Kind k, const char* loud, const char* pass, uint32_t absent, uint32_t cut, const std::string& why, double nowMs)
	{
		if(m_said[k] && nowMs - m_saidMs[k] < kEveryMs)
			return std::string();
		m_said[k] = true;
		m_saidMs[k] = nowMs;
		char b[512];
		std::snprintf(b, sizeof(b),
		              "%smodels: the %s pass's store drew %u instance(s) the drawn tap %s at a still camera (absent %u, cut tap %u)%s "
		              "(R3; totals: %llu such frames, %llu bridged frames; tickets 0789, 5976, at most every 10 s)",
		              loud, pass, absent + cut, *loud ? "should have held" : "no longer held", absent, cut, why.c_str(),
		              (unsigned long long)m_still, (unsigned long long)m_bridged);
		return b;
	}
	uint64_t m_bridged = 0, m_still = 0, m_rows = 0;
	uint32_t m_row = 0;
	double m_begun[kOften] = {};
	bool m_said[kKinds] = {};
	double m_saidMs[kKinds] = {};
};

}   // namespace srvmodels
