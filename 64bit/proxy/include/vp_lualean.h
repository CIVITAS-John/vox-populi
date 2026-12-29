// vp_lualean.h - ticket 5605 (fork #90): the lean crossing of a DLL Lua call, kRt_LuaCallLean (vp_wire.h). The record
// layout and its checks, shared by the x86 proxy (writer of the request, reader of the reply) and the x64 server (reader
// of the request, writer of the reply). Design: research/03-dll-engine-boundary/ipc-design-and-measurements.md 8.7.
// C++03 language, no standard library, no Lua: compiled by clang-cl -m32 against the VC9 headers (proxy) and by
// clang-cl -m64 against the MSVC 14 STL (server). Little-endian on both sides; values are copied with memcpy.
// Any change here is a change of the wire: raise vpw::kWireProtocol (proxy/tests/wire_protocol pins this file).
// Written 2026-12-15 for this repository (GPL-3.0-or-later).
//
// Request (the CALL payload of kRt_LuaCallLean), RequestBytes(argc) bytes exactly:
//   u32 fid    a DLL C function's id (kLCFunc's id; a server value, kLSRef, never goes lean)
//   u32 word   bits 0-2 the argument count (0..kMaxSlots), bits 30-31 the phase as kRt_LuaCall's nargs word (0 unknown,
//              1 open, 2 in flight); every other bit 0 (a reader refuses a request with one set)
//   argc x Slot (16 bytes each, in argument order; a trailing nil is sent as a slot, so the server's stack is what the
//              general crossing builds)
// Reply (the RETURN payload):
//   u32 kind   kRpNone (no result), kRpNil, kRpFalse, kRpTrue: nothing follows;
//              kRpNumber: f64 follows (8 bytes);
//              kRpGeneral: the rest is exactly kRt_LuaCall's RETURN (u32 status, then the results or the error
//              message), for an error, a string, a table, an instance, or more than one result.
#pragma once
#include <stdint.h>
#include <string.h>

namespace vpll {

const uint32_t kMaxSlots = 4;

// Slot tags.
enum SlotTag
{
	kSlNil = 0,
	kSlFalse = 1,
	kSlTrue = 2,
	kSlNumber = 3,    // bits: the f64's bytes
	kSlInstance = 4,  // type: TypeIndex of the token's type name (1-based); bits: the DLL object's server pointer (non-zero)
	kSlTagCount = 5
};

struct Slot
{
	uint32_t tag;
	uint32_t type;  // kSlInstance only; 0 otherwise
	uint64_t bits;  // kSlNumber: f64 bytes; kSlInstance: server pointer; 0 otherwise
};
typedef char SlotIs16Bytes[sizeof(Slot) == 16 ? 1 : -1];

// The instance types that may go lean: the type names the server sends in kLInstance (the pin's names; master's
// types arrive under the same names, srv_remote_lua.cpp PinTypeName). An instance of any other type makes the call
// general. Index 0 is "not listed"; TypeName(i) for i in 1..kTypeCount. Append only (a change is a wire change).
const uint32_t kTypeCount = 12;
inline const char* TypeName(uint32_t i)
{
	static const char* const k[kTypeCount] = {"Area", "City",  "Deal", "League",    "Player", "Plot",
	                                          "Team", "TeamTech", "TeamTechs", "Unit", "Game", "Map"};
	return (i >= 1 && i <= kTypeCount) ? k[i - 1] : 0;
}
// 1-based index of a type name of n bytes (no NUL needed), or 0 when it is not listed.
inline uint32_t TypeIndex(const char* name, uint32_t n)
{
	if (!name) return 0;
	for (uint32_t i = 1; i <= kTypeCount; ++i)
	{
		const char* t = TypeName(i);
		const uint32_t tn = (uint32_t)strlen(t);
		if (tn == n && memcmp(t, name, n) == 0) return i;
	}
	return 0;
}

// ---- the word ----
const uint32_t kArgcMask = 0x7u;
const uint32_t kPhaseShift = 30;
const uint32_t kReservedMask = ~(kArgcMask | (3u << kPhaseShift));
inline uint32_t MakeWord(uint32_t argc, uint32_t phaseBits /* already << 30, as PhaseWord() gives */)
{
	return (argc & kArgcMask) | (phaseBits & (3u << kPhaseShift));
}
inline uint32_t WordArgc(uint32_t w) { return w & kArgcMask; }
inline uint32_t WordPhase(uint32_t w) { return w >> kPhaseShift; }

// ---- slots ----
inline Slot SlotNil() { Slot s = {kSlNil, 0, 0}; return s; }
inline Slot SlotBool(bool b) { Slot s = {b ? (uint32_t)kSlTrue : (uint32_t)kSlFalse, 0, 0}; return s; }
inline Slot SlotNumber(double d)
{
	Slot s = {kSlNumber, 0, 0};
	memcpy(&s.bits, &d, 8);
	return s;
}
inline Slot SlotInstance(uint32_t type, uint64_t ptr) { Slot s = {kSlInstance, type, ptr}; return s; }
inline double SlotDouble(const Slot& s)
{
	double d;
	memcpy(&d, &s.bits, 8);
	return d;
}
// A slot a reader accepts: a known tag; type 0 and bits 0 where the tag has none (a number's bits are free); an
// instance with a listed type and a non-zero pointer.
inline bool SlotValid(const Slot& s)
{
	switch (s.tag)
	{
	case kSlNil:
	case kSlFalse:
	case kSlTrue: return s.type == 0 && s.bits == 0;
	case kSlNumber: return s.type == 0;
	case kSlInstance: return s.type >= 1 && s.type <= kTypeCount && s.bits != 0;
	default: return false;
	}
}

// ---- the request ----
inline uint32_t RequestBytes(uint32_t argc) { return 8u + 16u * argc; }
// Writes the request into p (RequestBytes(argc) bytes). argc <= kMaxSlots (the caller checked).
inline void PutRequest(uint8_t* p, uint32_t fid, uint32_t word, const Slot* s, uint32_t argc)
{
	memcpy(p, &fid, 4);
	memcpy(p + 4, &word, 4);
	for (uint32_t i = 0; i < argc; ++i) memcpy(p + 8 + 16 * i, &s[i], 16);
}
// Reads a request of exactly n bytes; false (nothing usable) for a wrong size, a reserved bit, too many slots or an
// invalid slot.
inline bool GetRequest(const uint8_t* p, uint32_t n, uint32_t& fid, uint32_t& word, Slot* s /* kMaxSlots */,
                       uint32_t& argc)
{
	if (!p || n < 8) return false;
	memcpy(&fid, p, 4);
	memcpy(&word, p + 4, 4);
	argc = WordArgc(word);
	if ((word & kReservedMask) != 0 || argc > kMaxSlots || n != RequestBytes(argc) || WordPhase(word) == 3u) return false;
	for (uint32_t i = 0; i < argc; ++i)
	{
		memcpy(&s[i], p + 8 + 16 * i, 16);
		if (!SlotValid(s[i])) return false;
	}
	return true;
}

// ---- the reply ----
enum ReplyKind
{
	kRpNone = 0,
	kRpNil = 1,
	kRpFalse = 2,
	kRpTrue = 3,
	kRpNumber = 4,
	kRpGeneral = 0x10
};
const uint32_t kScalarReplyMax = 12;  // the longest scalar reply (kRpNumber)
// Writes a scalar reply (kind kRpNone..kRpNumber) into p (kScalarReplyMax bytes); returns its size.
inline uint32_t PutScalarReply(uint8_t* p, uint32_t kind, double d)
{
	memcpy(p, &kind, 4);
	if (kind != kRpNumber) return 4;
	memcpy(p + 4, &d, 8);
	return 12;
}
// Reads a reply of n bytes. A scalar kind sets kind (and d for kRpNumber; the size must be exact). kRpGeneral sets
// general / generalN to the kRt_LuaCall RETURN bytes after the kind word. False for anything else.
inline bool GetReply(const uint8_t* p, uint32_t n, uint32_t& kind, double& d, const uint8_t*& general,
                     uint32_t& generalN)
{
	general = 0;
	generalN = 0;
	d = 0;
	if (!p || n < 4) return false;
	memcpy(&kind, p, 4);
	switch (kind)
	{
	case kRpNone:
	case kRpNil:
	case kRpFalse:
	case kRpTrue: return n == 4;
	case kRpNumber:
		if (n != 12) return false;
		memcpy(&d, p + 4, 8);
		return true;
	case kRpGeneral:
		general = p + 4;
		generalN = n - 4;
		return generalN >= 4;  // at least the status word
	default: return false;
	}
}

}  // namespace vpll
