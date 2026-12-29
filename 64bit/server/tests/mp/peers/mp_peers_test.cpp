// mp_peers_test.cpp - ticket 6046 (epic 5393): host test of the multiplayer peer check's rule, server/src/remote/
// srv_mp_peers.cpp built with SRV_MP_PEERS_OFFLINE (the class Peers: no DLL, no runtime, no network). A stand-in network
// of up to four machines carries the announcements; each order of delivery is a schedule the test chooses.
//
//     mp_peers_test.exe [--expect-fail]
//
// Output: "mp_peers_test: N passed, M failed"; exit 0 when none failed. --expect-fail adds one deliberately wrong
// expectation (exit 1, one "FAIL line"). Driven by run_mp_peers_test.py.
// Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#define SRV_MP_PEERS_OFFLINE 1
#include "srv_mp_peers.h"

#include <algorithm>
#include <deque>
#include <set>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace SrvMpPeers;

namespace SrvMpPeers
{
// What decides a machine's further behaviour with everybody human from the start and one build: whose announcements it
// holds, what they confirm, whether one of its own is due. The send counter and the own echo decide nothing.
struct PeersState
{
	static void Add(const Peers& p, int n, std::string& k)
	{
		k.append((const char*)&p.m_held, 8);
		k.append((const char*)&p.m_theirMask[0], 8 * (size_t)n);
		k.push_back(p.m_due ? 1 : 0);
	}
};
}  // namespace SrvMpPeers

namespace
{
int g_pass = 0, g_fail = 0;
void Check(bool ok, const char* what)
{
	if(ok)
		++g_pass;
	else
	{
		++g_fail;
		printf("FAIL line: %s\n", what);
	}
}
bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

const uint64_t kB = 0x1122334455667788ull;

struct Msg
{
	int from, to;
	int32_t w[kWords];
};

// A lobby: machine i plays player i. on[i]: patched with the switch on. In order per (from, to), any order between pairs.
struct Net
{
	std::vector<Peers> m;
	std::vector<bool> on;
	uint64_t humans;
	int turn, elapsed, sent;
	std::deque<Msg> q;
	bool echo;   // the sender gets its own message too, as in the game
	explicit Net(int n, uint64_t build = kB) : m(n), on(n, true), humans((1ull << n) - 1), turn(0), elapsed(0), sent(0), echo(true)
	{
		for(int i = 0; i < n; ++i)
			m[i].SetBuild(build);
	}
	void Update(int i)
	{
		if(!on[i] || !((humans >> i) & 1))
			return;
		m[i].Observe(turn, elapsed, i, humans);
		Msg x;
		if(!m[i].TakeSend(x.w))
			return;
		++sent;
		x.from = i;
		for(x.to = 0; x.to < (int)m.size(); ++x.to)
			if(((humans >> x.to) & 1) && (echo || x.to != i))
				q.push_back(x);
	}
	void UpdateAll()
	{
		for(int i = 0; i < (int)m.size(); ++i)
			Update(i);
	}
	void Deliver(size_t at)
	{
		const Msg x = q[at];
		q.erase(q.begin() + at);
		if(on[x.to])
			m[x.to].OnWords(x.from, x.w);
	}
	// Until nothing moves; false: it did not end
	bool Settle()
	{
		for(int i = 0; i < 300; ++i)
		{
			UpdateAll();
			if(q.empty())
				return true;
			while(!q.empty())
				Deliver(0);
		}
		return false;
	}
	bool Armed(int i) const { return m[i].NotArmed().empty(); }
	bool AllArmed() const
	{
		for(int i = 0; i < (int)m.size(); ++i)
			if(((humans >> i) & 1) && !Armed(i))
				return false;
		return true;
	}
	// The rule's promise: a check of an armed machine never stops another one that has the switch on
	bool Safe() const
	{
		std::string why;
		for(int a = 0; a < (int)m.size(); ++a)
			for(int b = 0; b < (int)m.size(); ++b)
				if(a != b && on[a] && on[b] && ((humans >> a) & 1) && ((humans >> b) & 1) && Armed(a) &&
				   m[b].Judge(a, &why) != kServe)
					return false;
		return true;
	}
};

void TestBuild()
{
	const std::string e(64, 'a'), e2 = std::string(63, 'a') + "b", d22(64, '2'), d43(64, '4');
	Check(BuildOf(e.c_str(), d22.c_str()) != 0 && BuildOf(e.c_str(), d22.c_str()) == BuildOf(e.c_str(), d22.c_str()),
	      "build: equal installs have the same build");
	Check(BuildOf(e.c_str(), d22.c_str()) != BuildOf(e.c_str(), d43.c_str()),
	      "build: the 22- and the 43-civilization install of one release do not match");
	Check(BuildOf(e.c_str(), d22.c_str()) != BuildOf(e2.c_str(), d22.c_str()), "build: a beta and its hotfix do not match");
	Check(BuildOf("unavailable (open error 5)", d22.c_str()) == 0 && BuildOf(e.c_str(), "") == 0 && BuildOf(NULL, NULL) == 0,
	      "build: a hash that could not be read gives no build");
}

void TestEqual()
{
	for(int n = 2; n <= 4; ++n)
	{
		Net net(n);
		Check(net.Settle() && net.AllArmed() && net.Safe(), "equal builds: everybody arms");
		Check(net.sent <= 3 * n, "equal builds: few announcements");
		const int sent = net.sent;
		for(net.turn = 1; net.turn < 50; ++net.turn)
			net.UpdateAll();
		Check(net.sent == sent && net.AllArmed(), "equal builds: no announcement without a reason afterwards");
	}
}

// Every order in which the messages can be delivered (per pair in order), by a depth-first walk
long g_states = 0, g_ends = 0;
std::set<std::string> g_seen;   // states already walked (the machines' tables and the messages under way)
std::string Key(const Net& net)
{
	std::string k;
	for(size_t i = 0; i < net.m.size(); ++i)
		PeersState::Add(net.m[i], (int)net.m.size(), k);
	// per pair, in order: how messages of different pairs lie among each other makes no difference
	for(int from = 0; from < (int)net.m.size(); ++from)
		for(int to = 0; to < (int)net.m.size(); ++to)
			for(size_t i = 0; i < net.q.size(); ++i)
				if(net.q[i].from == from && net.q[i].to == to)
					k.append((const char*)&net.q[i], sizeof(Msg));
	return k;
}
bool Walk(const Net& net, int depth)
{
	if(!g_seen.insert(Key(net)).second)
		return true;
	++g_states;
	if(!net.Safe())
		return false;
	if(net.q.empty())
		return ++g_ends, net.AllArmed();
	if(depth > 40 || g_states > 20000)
		return false;   // the bound counts as a failure: "every order" would not be true
	std::vector<std::pair<int, int> > done;
	for(size_t i = 0; i < net.q.size(); ++i)
	{
		const std::pair<int, int> pair(net.q[i].from, net.q[i].to);
		if(std::find(done.begin(), done.end(), pair) != done.end())
			continue;
		done.push_back(pair);
		Net next(net);
		next.Deliver(i);
		next.Update(pair.second);
		if(!Walk(next, depth + 1))
			return false;
	}
	return true;
}

void TestOrders()
{
	Net net(2);
	net.echo = false;
	net.UpdateAll();
	Check(Walk(net, 0), "two players: in every order an armed player's check is served, and both arm at the end");
	printf("two players: %ld states, %ld end states, all orders\n", g_states, g_ends);
	// three and four players: the orders are too many to walk; seeded random ones, the promise checked after every step
	uint32_t rnd = 6046;
	bool safe = true, ends = true;
	long steps = 0;
	for(int run = 0; run < 2000; ++run)
	{
		Net x(3 + run % 2);
		std::vector<int> start;   // the machines start at different times
		for(int i = 0; i < (int)x.m.size(); ++i)
			start.push_back(i);
		while((!start.empty() || !x.q.empty()) && steps < 100000000)
		{
			rnd = rnd * 1664525u + 1013904223u;
			const uint32_t r = rnd >> 8;
			++steps;
			if(!start.empty() && (x.q.empty() || r % 4 == 0))
			{
				const size_t i = (r >> 4) % start.size();
				x.Update(start[i]);
				start.erase(start.begin() + i);
			}
			else
			{
				// the first message of a random pair
				const Msg& pick = x.q[(r >> 4) % x.q.size()];
				size_t at = 0;
				while(x.q[at].from != pick.from || x.q[at].to != pick.to)
					++at;
				const int to = x.q[at].to;
				x.Deliver(at);
				if(std::find(start.begin(), start.end(), to) == start.end())
					x.Update(to);
			}
			safe = safe && x.Safe();
		}
		ends = ends && x.AllArmed();
	}
	Check(safe, "three and four players, 2000 random orders: an armed player's check is always served");
	Check(ends, "three and four players, 2000 random orders: all arm at the end");
	printf("three and four players: %ld steps\n", steps);
}

void TestLost()
{
	// a slow machine clears its table after the fast one's announcement had arrived
	Net net(2);
	net.Update(0);
	net.Deliver(0), net.Deliver(0);
	net.m[1].Reset();
	net.Update(1);
	while(!net.q.empty())
		net.Deliver(0);
	Check(!net.Armed(0) && net.Safe(), "lost: not armed while the other does not hold ours");
	Check(net.Settle() && net.AllArmed(), "lost: announced again and armed");
	Net one(2);
	one.UpdateAll();
	one.q.clear();
	Check(!one.Armed(0) && !one.Armed(1) && one.Settle() && !one.AllArmed() && one.Safe(),
	      "lost: every message lost: not armed, no stop between patched players");
}

void TestStop()
{
	std::string why;
	Net net(3);
	net.on[2] = false;   // without the patch, or with the switch off
	Check(net.Settle() && !net.Armed(0) && !net.Armed(1), "missing: nobody arms");
	Check(Has(net.m[0].NotArmed(), "player 2 has not announced"), "missing: the line names the player");
	Check(net.m[0].Judge(2, &why) == kStop && Has(why, "player 2"), "missing: their own check stops the game (R2)");
	Check(net.m[0].Judge(1, &why) == kServe, "missing: an announced player's check is still served");
	Check(net.m[0].Judge(-1, &why) == kDrop, "missing: a plot's check has no known sender: no stop");
	// player 2 hosts without the patch: the AI's objects come first, then the host's own player
	Check(net.m[0].Judge(9, &why) == kDrop, "missing: an AI object's check (sent by the host): no stop");
	// the EXE may hand a machine its own checks back (seen for the random number check, ticket 5750)
	Check(net.m[0].Judge(0, &why) == kServe, "own: our own check that comes back is never a stop, armed or not");
	Net host(2);
	host.Settle();
	Check(host.m[0].Judge(0, &why) == kServe && host.m[0].Judge(9, &why) == kServe && host.m[0].Judge(-1, &why) == kServe,
	      "own: armed: the host's own AI objects and plots that come back are served");
	Net two(2);
	two.m[1].SetBuild(kB + 1);
	Check(two.Settle() && !two.Armed(0) && !two.Armed(1), "other build: nobody arms, and it ends");
	Check(two.m[0].Judge(1, &why) == kStop && Has(why, "another VP64 build"), "other build: their check stops the game");
	Net none(2, 0);
	Check(none.Settle() && none.sent == 0 && !none.Armed(0), "no build id: nothing announced, not armed");
}

void TestLate()
{
	std::string why;
	for(int patched = 0; patched < 2; ++patched)
	{
		Net net(3);
		net.humans = 3;   // player 2 is an AI until turn 20
		net.Settle();
		net.turn = net.elapsed = 20;
		net.UpdateAll();
		Check(net.AllArmed(), "late: the two are armed before");
		net.humans = 7;
		net.on[2] = patched != 0;
		net.m[2].Reset(), net.m[2].NoteLoaded();
		net.m[0].Observe(20, 20, 0, 7), net.m[1].Observe(20, 20, 1, 7);
		Check(!net.Armed(0) && !net.Armed(1), "late: a joiner disarms at once");
		Check(net.m[0].Judge(2, &why) == kDrop, "late: a check of that slot in the joining turn is no stop");
		if(patched)
		{
			net.Update(2);
			Check(net.m[2].Judge(0, &why) == kDrop, "late: a check that reaches the joiner before the announcements is no stop");
			Check(net.Settle() && net.AllArmed() && net.Safe(), "late: with the switch on everybody arms again");
		}
		else
		{
			net.turn = 21, net.Settle();
			Check(net.m[0].Judge(2, &why) == kDrop, "late: without the patch: one turn later still waiting");
			net.turn = 22, net.Settle();
			Check(!net.Armed(0) && net.m[0].Judge(2, &why) == kStop, "late: without the patch: stopped after two turn changes");
		}
		net.humans = 3;
		net.UpdateAll();
		Check(net.Settle() && net.Armed(0) && net.Armed(1) && !net.m[0].Holds(2), "leaving: the AI took over: armed, forgotten");
	}
}

void TestLoad()
{
	std::string why;
	Net net(2);
	net.Settle();
	for(int i = 0; i < 2; ++i)
		net.m[i].Reset(), net.m[i].NoteLoaded();
	net.turn = net.elapsed = 90;
	net.Update(0);
	Check(!net.Armed(0) && net.m[0].Judge(1, &why) == kDrop, "load: the old announcement is forgotten, no stop yet");
	Check(net.Settle() && net.AllArmed(), "load: armed again");
	// a load of turn 0 is a load too
	Peers p;
	p.SetBuild(kB);
	p.NoteLoaded();
	p.Observe(0, 0, 0, 3);
	Check(p.Judge(1, &why) == kDrop, "load: a save of the first turn waits as well");
	// between the load and the first Update nobody is known: nothing is compared (another build or a player without the patch
	// may send)
	Peers q;
	q.SetBuild(kB);
	q.Reset(), q.NoteLoaded();
	Check(q.Judge(1, &why) == kDrop && q.Judge(9, &why) == kDrop && q.Judge(-1, &why) == kDrop,
	      "load: before the first Update a check of a human, an AI player or a plot is passed over");
	// a reconnect the slot did not show: forgotten here only; the other hears of it and announces again
	net.m[0].Disconnected(1);
	Check(!net.Armed(0) && net.m[0].Judge(1, &why) == kDrop, "reconnect: forgotten, no stop yet");
	Check(net.Settle() && net.AllArmed(), "reconnect: armed again");
}

void TestWords()
{
	Peers p;
	p.SetBuild(kB);
	int32_t w[kWords];
	Check(!p.TakeSend(w), "words: nothing before the game's start");
	p.Observe(0, 0, 40, 1ull << 40 | 1ull << 3);
	Check(p.TakeSend(w) && !p.TakeSend(w), "words: one announcement at the start");
	const int32_t other[kWords] = {7, 1, 2, 3, 4};
	Check(!p.OnWords(3, other) && !p.Holds(3), "words: a message without the magic goes to the DLL");
	Check(p.OnWords(40, w) && p.OwnCameBack() && !p.Holds(40), "words: our own comes back and is not held");
	Check(p.OnWords(-1, w) && p.OnWords(64, w), "words: a player number out of range is taken and ignored");
	Peers a;
	a.SetBuild(kB);
	a.Observe(0, 0, 3, 1ull << 40 | 1ull << 3);
	a.OnWords(40, w);
	int32_t v[kWords];
	Check(a.TakeSend(v) && p.OnWords(3, v) && p.NotArmed().empty(), "words: a player above 31 (43 civilizations) is confirmed");
	v[0] += 1 << 8;
	p.OnWords(3, v);
	Check(Has(p.NotArmed(), "another VP64 build"), "words: another format is another build");
	p.TakeSend(v);
	for(int i = 0; i < 10; ++i)
		p.OnWords(3, w), p.TakeSend(v);
	Check(p.Sends() <= 12, "words: one answer per announcement at most");
	for(int i = 0; i < 2 * kMaxSends; ++i)
		p.Disconnected(3), p.OnWords(3, w), p.TakeSend(v);
	Check(p.Sends() == kMaxSends, "words: the cap holds");
}
}  // namespace

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	TestBuild();
	TestEqual();
	TestOrders();
	TestLost();
	TestStop();
	TestLate();
	TestLoad();
	TestWords();
	if(argc > 1 && strcmp(argv[1], "--expect-fail") == 0)
		Check(kCode == 0, "deliberately wrong: kCode 0");
	printf("mp_peers_test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
