// vp_wait_note.h - what a server thread is waiting in, written before the wait, read by the proxy when the server does not
// answer (ticket 5792, fork #116; research/03-dll-engine-boundary/proxy-design.md 45). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where: the spare part of the lock-want memory (vp_wire.h kLockShmPrefix; one 4096-byte page the proxy makes zeroed and
// both processes map whole; its first 64 bytes are the lock-want words), from kPageOffset. One slot per channel, written
// only by the server thread bound to that channel, read only by the proxy and only when a wait has failed.
//
// Cost: raises come by the hundred thousand in a huge turn, so a write is a few plain stores: no lock, no allocation, no
// system call (GetTickCount, the caller's, is a read of shared memory).
//
// Order: both sides are x86 or x64, where a processor makes its stores visible in program order and does not pass a load
// before an older load. _ReadWriteBarrier keeps the compiler to the same order; with the volatile members this does not
// depend on /volatile:ms (clang-cl's default for these targets). The sequence word is odd while its slot is written.
//
// The reader trusts nothing: another server's page, an older server (zeros), a slot that stays odd, a value out of range or
// a name with an unexpected character all read as "unknown" with a reason, never as text.
#pragma once
#include <intrin.h>
#include <stddef.h>
#include <stdint.h>

namespace vpwn
{
enum : uint32_t
{
	kPageBytes = 4096,
	kPageOffset = 1024,
	kMagic = 0x4E575056u,  // "VPWN"
	kVersion = 1,
	kSlots = 3,            // ui, core, aux: the channel's index
	kNameBytes = 64,       // the event's name with its end; a longer one is cut
	kMaxCount = 1000,      // a depth or a number of lock levels above it is not believed
	kReadTries = 1000
};

enum State : uint32_t
{
	kIdle = 0,
	kRaising = 1,    // a GameEvents raise went to the EXE, no answer yet
	kTakingBack = 2  // the answer is there; the thread takes the lent levels of the game-core lock again
};

struct Slot
{
	volatile uint32_t seq;
	volatile uint32_t state;   // State
	volatile uint32_t depth;   // raises inside raises
	volatile uint32_t lent;    // levels of the game-core lock given back for them
	volatile uint32_t since;   // GetTickCount at the innermost raise (kTakingBack: at that raise too)
	volatile uint32_t saving;  // 1 while the thread serves a save's Write
	uint32_t reserved[10];
	volatile char name[kNameBytes];
};

struct Page
{
	volatile uint32_t magic;
	volatile uint32_t version;
	volatile uint32_t serverPid;  // written last
	uint32_t reserved[13];
	Slot slot[kSlots];
};

static_assert(sizeof(Slot) == 128 && sizeof(Page) == 64 + kSlots * 128, "the wait note's layout");
static_assert(kPageOffset + sizeof(Page) <= kPageBytes, "the wait note fits the page");

// ---- the server's side ----------------------------------------------------------------------------------------------
// Once at the boot, before the first slot is written. An earlier server's note (the same proxy process) is wiped first.
inline void InitPage(Page* p, uint32_t serverPid)
{
	p->serverPid = 0;
	_ReadWriteBarrier();
	volatile uint32_t* w = reinterpret_cast<volatile uint32_t*>(&p->slot[0]);
	for (uint32_t i = 0; i < kSlots * sizeof(Slot) / 4; ++i) w[i] = 0;
	p->magic = kMagic;
	p->version = kVersion;
	_ReadWriteBarrier();
	p->serverPid = serverPid;
}

// What the thread last wrote, kept by the thread itself (thread-local in the server), so that the end of an inner raise can
// put the outer one back.
struct Raise
{
	const char* name;
	uint32_t lent, since;
};
struct Thread
{
	Raise cur;
	uint32_t depth;
};

inline void WriteName(Slot* s, const char* name)
{
	if (!name || !*name) name = "unnamed";
	uint32_t i = 0;
	for (; i < kNameBytes - 1 && name[i]; ++i) s->name[i] = name[i];
	s->name[i] = 0;
}
inline void Open(Slot* s)
{
	s->seq = s->seq + 1;
	_ReadWriteBarrier();
}
inline void Close(Slot* s)
{
	_ReadWriteBarrier();
	s->seq = s->seq + 1;
}

// slot may be NULL everywhere (no page, a thread of no channel): nothing is written.
inline void BeginRaise(Slot* s, Thread& t, const char* name, uint32_t lent, uint32_t now, Raise* outer)
{
	*outer = t.cur;
	t.cur.name = name;
	t.cur.lent = lent;
	t.cur.since = now;
	++t.depth;
	if (!s) return;
	Open(s);
	s->state = kRaising;
	s->depth = t.depth;
	s->lent = lent;
	s->since = now;
	WriteName(s, name);
	Close(s);
}
// The EXE has answered: what follows is the wait for the lock, not for a listener.
inline void Answered(Slot* s)
{
	if (!s) return;
	Open(s);
	s->state = kTakingBack;
	Close(s);
}
inline void EndRaise(Slot* s, Thread& t, const Raise& outer)
{
	t.cur = outer;
	--t.depth;
	if (!s) return;
	Open(s);
	s->depth = t.depth;
	if (t.depth)
	{
		s->state = kRaising;
		s->lent = outer.lent;
		s->since = outer.since;
		WriteName(s, outer.name);
	}
	else
		s->state = kIdle;
	Close(s);
}
inline void SetSaving(Slot* s, bool on)
{
	if (!s) return;
	Open(s);
	s->saving = on ? 1u : 0u;
	Close(s);
}

// ---- the proxy's side -----------------------------------------------------------------------------------------------
struct Seen
{
	const char* unknown;  // NULL: the fields below hold; else why they do not
	uint32_t state, depth, lent, since, saving;
	char name[kNameBytes];  // "" when no raise is in progress
};

inline Seen Unknown(const char* why)
{
	Seen r = Seen();
	r.unknown = why;
	return r;
}

// page: the Page inside the mapped memory, or NULL. Takes no lock and never waits for the writer longer than its tries.
inline Seen Read(const Page* p, uint32_t serverPid, uint32_t channel)
{
	if (!p) return Unknown("no shared memory");
	if (p->magic != kMagic) return Unknown("this server writes no note");
	if (p->version != kVersion) return Unknown("another version of the note");
	if (!serverPid || p->serverPid != serverPid) return Unknown("the note of another server process");
	if (channel >= kSlots) return Unknown("a channel without a note");
	const Slot* s = &p->slot[channel];
	Seen r = Seen();
	bool whole = false;
	for (uint32_t k = 0; k < kReadTries && !whole; ++k)
	{
		const uint32_t before = s->seq;
		_ReadWriteBarrier();
		if (before & 1)
		{
			_mm_pause();
			continue;
		}
		r.state = s->state;
		r.depth = s->depth;
		r.lent = s->lent;
		r.since = s->since;
		r.saving = s->saving;
		for (uint32_t i = 0; i < kNameBytes; ++i) r.name[i] = s->name[i];
		_ReadWriteBarrier();
		whole = s->seq == before;
	}
	if (!whole) return Unknown("the note was being written");
	if (r.state > kTakingBack || r.depth > kMaxCount || r.lent > kMaxCount || r.saving > 1 ||
	    (r.state == kIdle) != (r.depth == 0))
		return Unknown("the note holds a value out of range");
	if (r.state == kIdle)
	{
		r.name[0] = 0;
		return r;
	}
	uint32_t n = 0;
	for (; n < kNameBytes && r.name[n]; ++n)
	{
		const char c = r.name[n];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
			return Unknown("the note's name is not an event's name");
	}
	if (n == 0 || n == kNameBytes) return Unknown("the note's name is not an event's name");
	return r;
}
}  // namespace vpwn
