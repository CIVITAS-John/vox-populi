// proxy_server_state.cpp - see proxy_server_state.h (ticket 5792). Pure: no engine, no vpipc, no system call.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_server_state.h"
#include <stdarg.h>
#include <stdio.h>

namespace ProxyServerState
{
namespace
{
std::string Fmt(const char* f, ...)
{
	char b[600];
	va_list ap;
	va_start(ap, f);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, f, ap);
	va_end(ap);
	return b;
}

std::string MessageText(const Message& m)
{
	if (m.kind == 0) return "none";
	const char* kind = m.kind == 1 ? "the call " : m.kind == 2 ? "the answer to " : m.kind <= 4 ? "a piece of " : NULL;
	return kind ? kind + m.method : std::string("unknown");
}

std::string NoteText(const Facts& f, const vpwn::Seen& s)
{
	if (s.unknown) return std::string("unknown (") + s.unknown + ")";
	std::string r;
	if (s.state == vpwn::kIdle)
		r = "no raise";
	else
	{
		// wall time (GetTickCount counts a sleep), while the limit counts running time (ticket 5789)
		const uint32_t ms = f.now - s.since;
		std::string age;
		if (ms < 0x80000000u)
		{
			age = Fmt("%u s", ms / 1000);
			if (f.limitMs && ms / 1000 > f.limitMs / 1000 + kClockExtraS) age += " by the clock, a sleep of the computer included";
		}
		else
			age = "an unknown time";
		if (s.state == vpwn::kRaising)
			r = std::string("raising GameEvents.") + s.name + " for " + age;
		else
			r = std::string("GameEvents.") + s.name + " (raised " + age + " ago) was answered, the game-core lock is being taken again";
		if (s.depth > 1) r += Fmt(", the innermost of %u raises", s.depth);
	}
	r += s.saving ? "; a save was being written" : "; no save";
	if (s.state != vpwn::kIdle) r += s.lent ? Fmt("; %u lock level(s) lent", s.lent) : std::string("; no lock level lent");
	return r;
}
}  // namespace

Facts::Facts() : pid(0), heart(kHeartUnknown), limitMs(0), channel(-1), now(0), haveMessages(false)
{
	for (uint32_t i = 0; i < vpwn::kSlots; ++i) note[i] = vpwn::Unknown("not read");
}

const char* ChannelName(int channel)
{
	return channel == 0 ? "ui" : channel == 1 ? "core" : channel == 2 ? "aux" : "?";
}

std::string Span(unsigned long ms)
{
	if (ms >= 120000 && ms % 60000 == 0) return Fmt("%lu minutes", ms / 60000);
	const unsigned long s = ms < 1000 ? 1 : ms / 1000;
	return Fmt("%lu second%s", s, s == 1 ? "" : "s");
}

std::vector<std::string> Lines(const Facts& f)
{
	std::vector<std::string> r;
	if (f.limitMs)
		r.push_back(Fmt("the wait: no message from the server for the limit of %lu s (channel %s)", f.limitMs / 1000,
		                ChannelName(f.channel)));
	r.push_back(Fmt("server state: alive, no answer (pid %lu; heartbeat %s)", f.pid,
	                f.heart == kHeartRuns ? "runs" : f.heart == kHeartStill ? "stands still" : "unknown"));
	bool same = true;  // one line when no channel can be read, for one reason (an older server)
	for (uint32_t i = 0; i < vpwn::kSlots; ++i) same = same && f.note[i].unknown && f.note[i].unknown == f.note[0].unknown;
	if (same)
		r.push_back("server channels: " + NoteText(f, f.note[0]));
	else
		for (uint32_t i = 0; i < vpwn::kSlots; ++i)
			r.push_back(std::string("server channel ") + ChannelName((int)i) + ": " + NoteText(f, f.note[i]));
	for (uint32_t i = 0; f.haveMessages && i < vpwn::kSlots; ++i)
		if (f.server[i].kind || f.game[i].kind)
			r.push_back(std::string("channel ") + ChannelName((int)i) + ": last message of the server: " + MessageText(f.server[i]) +
			            "; of the game: " + MessageText(f.game[i]));
	r.push_back("note: these lines say where each side waited, not which side is at fault");
	return r;
}

int Saving(const Facts& f)
{
	bool unknown = false;
	for (uint32_t i = 0; i < vpwn::kSlots; ++i)
	{
		if (f.note[i].unknown)
			unknown = true;
		else if (f.note[i].saving)
			return 1;
	}
	return unknown ? -1 : 0;
}

std::string Advice(unsigned long limitMs, int saving)
{
	std::string r = limitMs ? "It gave no answer for " + Span(limitMs) + ". " : std::string();
	if (saving == 1)
		r += "The game was writing a save at that moment, so that file may be incomplete. To go on, load the save before it.";
	else
		r += "To go on, load your newest save; if it does not load, take the one before it.";
	return r;
}
}  // namespace ProxyServerState
