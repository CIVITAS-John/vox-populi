// srv_model_r5.h - which PASSED records of a tap 0789's hand-over rule R5 leaves to the EXE (ticket 0845). Header only,
// included by the layer (srv_model_layer_c5r.cpp, drawsAtP) and by server/tests/render/cities/models_test.cpp (the layer
// is not in that test's link). Written 2026-11-27 for this repository (GPL-3.0-or-later);
// research/05-graphics-composition/city-renderer.md 13.12, model-store.md 1.
//
// R5 (architect-2026-11-25-retained-world.md 6.3) draws at frame P a PASSED record of tap C (C = P - 1) whose key is in
// the identity set P's drops use, on the premise that the compositor drops that key's draw at P (a hand-over: the EXE drew
// it at C, the server draws it at P). A passed record that carries none of NOT_IN_SET, BIT_OFF, UNHASHED and HELD (and is
// not DROPPED) had its key in the set under a latched bit at C and was passed all the same. For a CPU-built mesh (walls,
// the Great Wall, the road and rail bridge: an R32 draw the server draws from the copied buffers, city-renderer.md 13)
// that means one of its two buffers was not an entry of the compositor's geometry section (`cpu_nogeom`: freed by the
// section's LRU or idle rule and not yet copied again, or refused `full`), or the bound shaders' read-back differed
// (`mismatch`). Such a draw was not droppable at C, so at P the compositor passes it again (the entry still missing) or,
// once it is droppable, HOLDS it for one frame (ticket 0788: its hold table: the key was not droppable at C): the
// EXE draws it at P in every case, and R5 drew it a second time (the double of 13.12; 0791 made it last as long as the
// entry is missing, because the kept buffers keep the key in the set).
//
// The cost [C, unit_filter.cpp]: only with the hold off (C5_SHELL_MODEL_HOLD=0, diagnostic) or for a key the hold table
// had no slot for (g_holdFull, logged LOUD once) does the compositor drop the draw at the entry's return frame without a
// hold; that frame then lacks the mesh (the layer counts it, `r5cpu holes=`).
#pragma once

#include <stdint.h>
#include <string.h>

#include <unordered_set>

#include "../srv_latch_ring.h"   // ticket 5730: LatchRing
#include "shell_model_scene.h"   // VPMODEL_CLASS_* (ticket 5728: ReadHandTap)
#include "shell_model_tap.h"
#include "shell_shared.h"   // VPMODE_* (ticket 5728)

namespace srvmodels {

// The flags of a record the compositor passed although its key was droppable by the set and the latch at C
inline bool PassedInSetAndLatched(uint8_t flags)
{
	return (flags & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_HELD | VPMTAP_DRAW_NOT_IN_SET | VPMTAP_DRAW_BIT_OFF | VPMTAP_DRAW_UNHASHED)) == 0;
}

// Ticket 0845: R5 leaves this record of tap C to the EXE (does not draw it at P): a CPU-built mesh's record passed although
// its key was in the set under a latched bit. Every other record (any record of a key a model file holds; a CPU-built
// one with NOT_IN_SET, BIT_OFF, UNHASHED or HELD; a DROPPED one) is decided by R5 exactly as before.
inline bool R5LeavesToExe(uint8_t flags, bool cpuBuilt) { return cpuBuilt && PassedInSetAndLatched(flags); }

// ---- ticket 5774: the compositor's word for the next frame (shell_model_tap.h VPMTAP_RULE_NEXT, VPMTAP_DRAW_EXE_NEXT;
// city-renderer.md 10.11) ----
// Who draws a key in frame P is decided by one side, the compositor, when it publishes tap C = P - 1, with the set, the latch
// and the hold it uses in P. Under the rule the server draws in P exactly the records of C without EXE_NEXT, and of its store
// only instances of a key that C names as the server's (a record without EXE_NEXT): a key with EXE_NEXT, or without any record
// in C, is the EXE's in P. It asks neither its sets nor its mode bits, so it does not matter which side changed first.
// `next`: the frame drawn is the very next Present after the tap, and the first after a start, a load, a new device or a live
// switch is over (ModelLayer::setNextFrame); else, or without the header bit, the rules before 5774: twice at worst.
inline bool TapRule(uint32_t boxFlags, bool next) { return next && (boxFlags & VPMTAP_RULE_NEXT) != 0; }
inline bool ServerDrawsNext(uint8_t flags) { return (flags & (VPMTAP_DRAW_EXE_NEXT | VPMTAP_DRAW_UNHASHED)) == 0; }

// Ticket 0845: the cost counted exactly (`r5cpu holes=`): the keys whose passed record R5 left to the EXE in one accepted
// tap, and in the next accepted tap, when it is the very next Present, the records of those keys held DROPPED without
// HELD: the compositor dropped the key in that frame without its hold, and the server (which drew the earlier tap there)
// did not draw it. Per accepted tap: holesIn() for each of its CPU-built records, then next(), then leave() for each
// record R5 leaves to the EXE.
class R5CpuHoles
{
public:
	bool isHole(int64_t present, uint64_t key, uint8_t flags) const
	{
		return !m_left.empty() && present == m_present + 1 && (flags & VPMTAP_DRAW_DROPPED) && !(flags & VPMTAP_DRAW_HELD) &&
		       m_left.count(key) != 0;
	}
	void next(int64_t present)
	{
		m_left.clear();
		m_present = present;
	}
	void leave(uint64_t key) { m_left.insert(key); }
	void clear() { next(-1); }
	size_t left() const { return m_left.size(); }

private:
	std::unordered_set<uint64_t> m_left;
	int64_t m_present = -1;
};

// ---- ticket 5728: what a tap's records say the EXE drew, for the hand-over's check of itself (ModelHandOver below) ----
//
// The header's latchedBits is the compositor's latch at the Present. It is no witness of the frame's draws: after one second
// without a Present the compositor clears the latch (ticket 0040's rule), also when every draw of the frame had been dropped
// before (live-options.md 6.2, SLOT 5728: 9 frames called a double, every city and landmark draw dropped). The record of each
// draw says what became of it: the EXE drew it exactly when the record lacks DROPPED.
//
// A record the EXE drew is a double only if the server drew the same model in that frame, which the tap it drew from says
// (`from`, one Present older as a rule; what the model store added to the frame is not asked: live-options.md 6.2). The others
// are counted by the reason the record carries; one without a reason is a fault.
struct HandTap
{
	bool records = false;     // the tap holds a record of any class
	uint32_t present = 0;     // classes with a record
	uint32_t dropped = 0;     // classes with a record the EXE did not draw
	uint32_t twice = 0;       // classes of which the EXE drew a model that the server drew in that frame too
	uint32_t cleared = 0;     // classes whose latch 0040's rule cleared in the frame (the compositor's own mark)
	// records the EXE drew of models the server did not draw, while it drew the class
	uint32_t held = 0;        // the one frame of 0788 for a key not droppable in the frame before
	uint32_t unhashed = 0;    // a texture without its hash yet, so no key
	uint32_t unset = 0;       // the key is not in the identity set
	uint32_t unlatched = 0;   // the latch did not have the class at the draw
	uint32_t cpu = 0;         // a CPU-built mesh whose geometry is missing (ticket 0845)
	uint32_t fault = 0;       // none of these: in the set, hashed, not held, latched (also while the server draws nothing of the class)
	uint32_t joined = 0;      // records both drew for the one frame in which their key joined the identity set (JoinedSet)
	uint32_t source = 0;      // only of a tap without records: classes of which the tap the server drew from has a record it draws
};

// The class bit of a record; 0: an animated part whose key is in no identity set
inline uint32_t TapRecordBit(const VPModelTapDraw& d)
{
	if(d.cls == VPMODEL_CLASS_BLOCK || d.cls == VPMODEL_CLASS_SINGLE)
		return VPMODE_CITIES;
	if(d.cls == VPMODEL_CLASS_INST)
		return VPMODE_LANDMARKS;
	return d.bits == VPMODE_CITIES || d.bits == VPMODE_LANDMARKS ? d.bits : 0u;
}

// The layer's choice (drawsAtP) for a record of the tap a frame is drawn from, of a class the server draws there. inSet: its
// key is in the identity set the frame's drops use. r5: the model store's rules are on. rule: the frame was drawn under ticket
// 5774's rule (TapRule): then the record's own word, whatever else it says.
inline bool ServerDrewRecord(uint8_t flags, uint32_t keyFlags, bool inSet, bool r5, bool rule)
{
	if(rule)
		return ServerDrawsNext(flags);
	if(flags & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_HELD))
		return true;
	return r5 && inSet && !(flags & VPMTAP_DRAW_UNHASHED) && !R5LeavesToExe(flags, (keyFlags & VPMKEY_INDEX32) != 0);
}

// The draw table of a tap image; null: none, or not inside the image
inline const uint8_t* TapDraws(const uint8_t* image, size_t n, uint32_t& count)
{
	count = 0;
	VPModelTapFrame h;
	if(!image || n < sizeof(h))
		return nullptr;
	memcpy(&h, image, sizeof(h));
	if(!h.drawCount || h.drawBytes != sizeof(VPModelTapDraw) || h.drawOffset > n ||
	   (uint64_t)h.drawCount * sizeof(VPModelTapDraw) > n - h.drawOffset)
		return nullptr;
	count = h.drawCount;
	return image + h.drawOffset;
}

// The one double of a key that joins the identity set, older than ticket 5728: at P - 1 its draw was passed because the key was
// not in the set (c); at P the key is in it, so R5 (0789) draws c, and the compositor holds the key for its first droppable frame
// (0788), so the EXE draws d. Only this: a record of P without HELD, one of P - 1 whose key was in the set, or one the latch
// passed at P - 1 is no such case (an animated part without a set has no class, so no latch bit either).
inline bool JoinedSet(const VPModelTapDraw& d, const VPModelTapDraw& c)
{
	return (d.flags & VPMTAP_DRAW_HELD) && !(d.flags & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_NOT_IN_SET)) &&
	       (c.flags & VPMTAP_DRAW_NOT_IN_SET) && !(c.flags & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_HELD)) &&
	       (!(c.flags & VPMTAP_DRAW_BIT_OFF) || !TapRecordBit(c));
}

// The class of the records of `from` that the server drew with d's key; 0: it drew none. joined: every one of them is JoinedSet's
// (never under 5774's rule: there no key is drawn twice when it joins)
inline uint32_t ServerDrewKey(const VPModelTapDraw& d, const uint8_t* fromDraws, uint32_t fromCount, bool r5, bool rule, bool& joined)
{
	const bool inSet = !(d.flags & VPMTAP_DRAW_NOT_IN_SET);
	uint32_t r = 0;
	joined = true;
	for(uint32_t k = 0; k < fromCount; ++k)
	{
		VPModelTapDraw c;
		memcpy(&c, fromDraws + (size_t)k * sizeof(c), sizeof(c));
		if(c.key.ib == d.key.ib && c.cls == d.cls && memcmp(&c.key, &d.key, sizeof(c.key)) == 0 &&
		   ServerDrewRecord(c.flags, c.key.flags, inSet, r5, rule))
		{
			r |= TapRecordBit(c) | TapRecordBit(d);
			joined = joined && !rule && JoinedSet(d, c);
		}
	}
	joined = joined && r != 0;
	return r;
}

// The classes of which the server draws a record of `from`, when the tap of the frame itself has no record to say which keys are
// in the set there: by the set of `from` (a key that joins it in just that frame is missed)
inline uint32_t ServerDrewClasses(const uint8_t* fromDraws, uint32_t fromCount, bool r5, bool rule)
{
	uint32_t r = 0;
	for(uint32_t k = 0; k < fromCount; ++k)
	{
		VPModelTapDraw c;
		memcpy(&c, fromDraws + (size_t)k * sizeof(c), sizeof(c));
		if(ServerDrewRecord(c.flags, c.key.flags, !(c.flags & VPMTAP_DRAW_NOT_IN_SET), r5, rule))
			r |= TapRecordBit(c);
	}
	return r;
}

// tap: the image of the tap of Present P. from: the tap the server drew frame P from; null with fromKnown: from none; null
// without: not at hand, then every record the EXE drew whose key the server has counts. drew: the classes the server drew in P.
// next: the layer drew P as the frame right after `from` (ModelLayer::setNextFrame), so under 5774's rule if from's header has it.
inline HandTap ReadHandTap(const uint8_t* tap, size_t n, const uint8_t* from, size_t fromN, bool fromKnown, uint32_t drew, bool r5,
                           bool next = false)
{
	HandTap r;
	VPModelTapFrame h;
	if(!tap || n < sizeof(h))
		return r;
	memcpy(&h, tap, sizeof(h));
	r.cleared = VPMTAP_LATCH_CLEARED(h.boxFlags);
	uint32_t count = 0, fromCount = 0;
	const uint8_t* draws = TapDraws(tap, n, count);
	const uint8_t* fromDraws = TapDraws(from, fromN, fromCount);
	VPModelTapFrame fh;
	memset(&fh, 0, sizeof(fh));
	if(from && fromN >= sizeof(fh))
		memcpy(&fh, from, sizeof(fh));
	const bool rule = TapRule(fh.boxFlags, next);
	r.records = count != 0;
	if(!count)
		r.source = from || fromKnown ? ServerDrewClasses(fromDraws, fromCount, r5, rule) & drew : drew;   // not at hand: in doubt, all
	for(uint32_t i = 0; i < count; ++i)
	{
		VPModelTapDraw d;
		memcpy(&d, draws + (size_t)i * sizeof(d), sizeof(d));
		const uint32_t bit = TapRecordBit(d);
		r.present |= bit;
		if(d.flags & VPMTAP_DRAW_DROPPED)
		{
			r.dropped |= bit;
			continue;
		}
		const bool cpu = (d.key.flags & VPMKEY_INDEX32) != 0;
		if(bit ? !(bit & drew) : !drew)   // the server drew nothing of the class: only a record without a reason is of interest
		{
			r.fault += (bit && !cpu && PassedInSetAndLatched(d.flags)) ? 1u : 0u;
			continue;
		}
		bool joined = false;
		const uint32_t twice = from || fromKnown ? ServerDrewKey(d, fromDraws, fromCount, r5, rule, joined) & drew
		                                         : (d.flags & VPMTAP_DRAW_NOT_IN_SET) ? 0u : bit;
		if(twice && joined)
			r.joined++;
		else if(twice)
			r.twice |= bit ? bit : twice;
		else if(d.flags & VPMTAP_DRAW_HELD)
			r.held++;
		else if(d.flags & VPMTAP_DRAW_UNHASHED)
			r.unhashed++;
		else if(d.flags & VPMTAP_DRAW_NOT_IN_SET)
			r.unset++;
		else if(d.flags & VPMTAP_DRAW_BIT_OFF)
			r.unlatched++;
		else if(cpu)
			r.cpu++;
		else
			r.fault++;
	}
	return r;
}

// The latch the EXE's draws of a tap's frame obeyed, for serverDraws below: the header's latchedBits, and, only where the
// compositor marks that its one-second rule cleared a class in that frame, the class too if a draw of it was DROPPED or HELD
// before the clearing. Its keys were droppable in that frame, so the compositor drops them in the next one whatever the
// header says: left to the EXE, the class would be drawn by nobody there (live_handover_stall). A clearing before the draws leaves
// neither flag, so the class stays the EXE's.
inline uint32_t TapObeyed(const uint8_t* image, size_t n)
{
	VPModelTapFrame h;
	if(!image || n < sizeof(h))
		return 0;
	memcpy(&h, image, sizeof(h));
	uint32_t open = VPMTAP_LATCH_CLEARED(h.boxFlags) & ~h.latchedBits, r = h.latchedBits, count = 0;
	const uint8_t* draws = open ? TapDraws(image, n, count) : nullptr;
	for(uint32_t i = 0; i < count && open; ++i)
	{
		VPModelTapDraw d;
		memcpy(&d, draws + (size_t)i * sizeof(d), sizeof(d));
		const uint32_t b = (d.flags & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_HELD)) ? TapRecordBit(d) & open : 0u;
		r |= b;
		open &= ~b;
	}
	return r;
}

// ---- ticket 5728: the hand-over of a class (VPMODE_CITIES, VPMODE_LANDMARKS) switched in a running game ----
//
// Who draws a class in frame P is the compositor's latch: the word written at Present P - 1 (VPShellMode latchedWord,
// latchedPresent) rules the EXE's draws of frame P, and in the first frame it has the class's bit the compositor still HOLDS
// every key of the class (ticket 0788). So the EXE draws the class in frame P exactly when the latch for P or the latch for
// P - 1 lacks the bit, and the server draws it in every other frame. The tap the server draws is one Present older than the
// frame: its DROPPED and BIT_OFF flags say what the EXE did at P - 1. Taken alone they draw the class twice in the first
// frame after a switch in either direction (live-options.md 6.2), so in a hand-over the latch decides for the whole class.
//
// Outside a hand-over (no live switch of the class) serverDraws gives the mode bits as they are and exeDraws nothing: R5 and
// the DROPPED rule decide record for record as before.
//
// It also checks itself. Every frame of a hand-over, and kWatchFrames frames after it, is judged by the records of the tap of
// its Present (HandTap above), per class, and never by the latch in the headers:
// - both: the EXE drew a model that the server drew in the frame too; a key that joins the identity set, which both draw for one
//   frame without any switch, has its own count of records (JoinedSet) and is neither LOUD nor in `both`;
// - neither: the compositor dropped a draw of the class, and the server drew nothing of it;
// - a tap with records, but none of the class, cannot say it: its own count, no fault (no city in view);
// - a tap without any record is a fault where the server drew a model in the frame: a record of the class in the tap it drew from
//   (HandTap::source), or anything the model store added (storeDrew; it does not say the class). Where it drew none, the frame
//   had no world (the frames of a load after the latch is set again): counted with those the tap cannot say. If the compositor
//   marks that its one-second rule cleared the latch in that frame (a load's screen), the frame has its own count;
// - a record the EXE drew although the compositor had no reason to pass it is a fault (HandTap::fault).
class ModelHandOver
{
public:
	static const uint32_t kClasses = VPMODE_CITIES | VPMODE_LANDMARKS;
	static const int kWatchFrames = 4000;   // over a minute at 60 frames a second
	struct Counters
	{
		int64_t checked = 0, both = 0, neither = 0;   // class-frames
		int64_t unchecked = 0;      // taps that did not follow the one before them (frames without a tap lie between), or of no frame drawn
		int64_t classAbsent = 0;    // class-frames the tap cannot say: no record of the class
		int64_t empty = 0;          // class-frames the server drew a model in, the tap without any record and without the compositor's mark
		int64_t latchCleared = 0;   // the same with the mark: the compositor had cleared its latch in that frame
		int64_t held = 0, unhashed = 0, unset = 0, unlatched = 0, cpu = 0, fault = 0, joined = 0;   // records (HandTap)
	};
	struct Said   // what one tap says of its frame: classes, and records the EXE drew without a reason
	{
		uint32_t both = 0, neither = 0, empty = 0, cleared = 0, fault = 0;
		bool loud() const { return (both | neither | empty | fault) != 0; }
	};

	// The classes `bits` are switched live: those in `on` on, the others off.
	void begin(uint32_t bits, uint32_t on)
	{
		bits &= kClasses;
		m_switched |= bits;
		m_leaving = (m_leaving | (bits & ~on)) & ~(bits & on);
		for(int i = 0; i < 2; ++i)
			if(bits & bitOf(i))
			{
				m_unlatched[i] = false;
				m_haveCleared[i] = !m_latches.empty();
				m_clearedAt[i] = m_latches.empty() ? 0u : m_latches.newest().present;
			}
		m_watch = kWatchFrames;
	}
	bool active() const { return m_switched != 0 || m_watch > 0; }
	uint32_t switched() const { return m_switched; }
	uint32_t leaving() const { return m_leaving; }   // switched off; the latch is not yet clear of them for good

	// A sample of the compositor's latch (any time; the same Present twice is one latch, the first reading holds)
	void latch(uint32_t present, uint32_t word)
	{
		if(!m_latches.add(present, word & kClasses))
			return;
		for(int i = 0; i < 2; ++i)
		{
			const uint32_t b = bitOf(i);
			if(!(m_leaving & b) || (m_haveCleared[i] && present == m_clearedAt[i]))
				continue;
			if(word & b)
				m_unlatched[i] = false;   // the compositor read the word before the bit was cleared
			else if(!m_unlatched[i])
			{
				m_unlatched[i] = true;
				m_unlatchedAt[i] = present;
			}
		}
	}
	// The leaving classes the latch has lacked for two Presents: the EXE draws them, and the hand-over's taps have come
	uint32_t left() const
	{
		uint32_t r = 0;
		for(int i = 0; i < 2; ++i)
			if((m_leaving & bitOf(i)) && m_unlatched[i] && m_latches.newest().present - m_unlatchedAt[i] >= 2u)
				r |= bitOf(i);
		return r;
	}
	// Their hand-over is over; they stay switched (the server draws none of them) until they are switched on again
	void ended(uint32_t bits) { m_leaving &= ~bits; }

	// The classes the server draws in the frame with the id `frame` (the camera block's frameStamp). modeBits: the mode
	// writer's bits (for every class not switched). tapPresent / tapLatched: the tap the frame is drawn from (tapPresent 0 =
	// none) and the latch its own frame obeyed (TapObeyed).
	//
	// Certain while the frame is drawn is the latch of the Present before it: the compositor writes it at that Present, on the
	// thread that publishes the frame's camera afterwards. So the rule starts from L, the newest latch older than the frame:
	// the frame ends with Present L + 1 whatever its id is (ids run ahead of the Presents after a camera published twice
	// between two Presents), L's word is the latch it obeys, and the latch of Present L - 1 the one the frame before obeyed.
	// A camera drawn again gets the same L, so the same answer.
	uint32_t serverDraws(uint32_t frame, uint32_t modeBits, uint32_t tapPresent, uint32_t tapLatched)
	{
		uint32_t r = modeBits & kClasses & ~m_switched;
		const Latch* l = m_latches.before(frame);
		const uint32_t present = l ? l->present + 1u : frame;
		if(m_switched)
		{
			uint32_t now = l ? l->word : 0u;
			const Latch* p = l ? m_latches.before(l->present) : nullptr;
			if(p && l->present - p->present > kFrames)
				p = nullptr;   // a sample of an earlier hand-over: says nothing about now
			uint32_t was = p ? p->word : now;
			if(tapPresent && tapPresent == present)
				now = tapLatched;
			else if(tapPresent && tapPresent + 1u == present)
				was = tapLatched;
			r |= now & was & m_switched;
		}
		if(active())
		{
			Frame& f = m_frame[present % kFrames];
			if(!f.set || f.present != present)
				f.stored = false;   // a camera drawn again: what the store added to its first picture counts
			f.present = present;
			f.drew = r;
			f.from = tapPresent;
			f.set = true;
			m_newest = present;
		}
		return r;
	}
	// The model store added instances to the frame serverDraws was asked for last (of a class the server draws)
	void storeDrew()
	{
		Frame& f = m_frame[m_newest % kFrames];
		if(active() && f.set && f.present == m_newest)
			f.stored = true;
	}
	// For ReadHandTap: the classes the server drew in the frame that Present `present` ended, and the Present of the tap it
	// drew them from (0: none). False: no such frame, nothing to compare
	bool drewAt(uint32_t present, uint32_t& drew, uint32_t& from) const
	{
		const Frame& f = m_frame[present % kFrames];
		if(!active() || !f.set || f.present != present)
			return false;
		drew = f.drew;
		from = f.from;
		return true;
	}
	// The switched classes the EXE draws in the frame serverDraws gave `drawn` for: the server draws no record of them
	uint32_t exeDraws(uint32_t drawn) const { return m_switched & ~drawn; }
	// A class switched on that the server draws (`drawn`) under its mode bit is handed over: the old rules decide again
	void settle(uint32_t drawn, uint32_t modeBits) { m_switched &= ~(drawn & modeBits & ~m_leaving); }

	// An accepted tap: its Present, and what its records say (ReadHandTap with drewAt's answer)
	Said tap(uint32_t present, const HandTap& t)
	{
		Said r;
		const bool follows = m_haveTap && m_tapPresent + 1u == present;
		m_haveTap = true;
		m_tapPresent = present;
		if(!active())
			return r;
		if(m_watch > 0)
			--m_watch;
		const Frame& f = m_frame[present % kFrames];
		const bool known = f.set && f.present == present;
		if(!follows || !known)
			m_c.unchecked++;
		if(!known)
			return r;
		for(int i = 0; i < 2; ++i)
		{
			const uint32_t b = bitOf(i);
			const bool cleared = (t.cleared & b) != 0;
			if(!t.records && (f.drew & b) && (cleared || f.stored || (t.source & b)))
			{
				(cleared ? m_c.latchCleared : m_c.empty)++;
				(cleared ? r.cleared : r.empty) |= b;
				continue;
			}
			if(!((t.present | t.twice) & b))
			{
				m_c.classAbsent++;
				continue;
			}
			m_c.checked++;
			if(t.twice & b)
			{
				m_c.both++;
				r.both |= b;
			}
			if((t.dropped & b) && !(f.drew & b))
			{
				m_c.neither++;
				r.neither |= b;
			}
		}
		m_c.held += t.held;
		m_c.unhashed += t.unhashed;
		m_c.unset += t.unset;
		m_c.unlatched += t.unlatched;
		m_c.cpu += t.cpu;
		m_c.fault += t.fault;
		m_c.joined += t.joined;
		r.fault = t.fault;
		return r;
	}
	// A load begins, or the taps start again: the next tap has no tap before it. endWatch (a load): the frames after a
	// finished hand-over are no longer checked (a load's own changes of the bits are not a switch's)
	void forgetTaps(bool endWatch)
	{
		m_haveTap = false;
		if(endWatch)
			m_watch = 0;
	}
	const Counters& counters() const { return m_c; }

private:
	typedef srvrender::LatchRing::Latch Latch;
	struct Frame
	{
		uint32_t present = 0, drew = 0, from = 0;
		bool set = false, stored = false;   // stored: the model store added instances
	};
	static const uint32_t kFrames = 16;
	static uint32_t bitOf(int i) { return i == 0 ? VPMODE_CITIES : VPMODE_LANDMARKS; }

	uint32_t m_switched = 0, m_leaving = 0;
	srvrender::LatchRing m_latches;
	uint32_t m_clearedAt[2] = {0, 0}, m_unlatchedAt[2] = {0, 0};
	bool m_haveCleared[2] = {false, false}, m_unlatched[2] = {false, false};
	Frame m_frame[kFrames];
	uint32_t m_newest = 0;   // the Present of the frame serverDraws was asked for last
	bool m_haveTap = false;
	uint32_t m_tapPresent = 0;
	int m_watch = 0;
	Counters m_c;
};

}  // namespace srvmodels
