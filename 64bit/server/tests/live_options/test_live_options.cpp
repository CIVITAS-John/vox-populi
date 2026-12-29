// test_live_options.cpp - host test of SrvLiveOptions::OnMessage (server/src/srv_options.cpp) and LiveNextLoad
// (server/src/render/srv_live_handover.h), ticket 5732: the options that count from the next load. No DLL, no game, no
// renderer: the messages are the proxy's own format (EncodeLive), RenderOffer is this test's. The cases: a revision in play
// is offered and arms nothing; the same revision once more arms the next-load options and offers nothing; a field takes them
// once; an older revision is dropped; the network hold; and messages from two threads at once, as from two channels.
// Built and run by run_live_options_test.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_common.h"
#include "srv_options.h"
#include "srv_live_apply.h"
#include "vp64_ini_writer.h"
#include "render/srv_live_handover.h"
#include <atomic>
#include <mutex>
#include <stdarg.h>
#include <thread>
#include <vector>

static std::mutex g_mx;
static std::vector<std::string> g_log;
void SrvLog(const char* szFormat, ...)
{
	char sz[16384];
	va_list v;
	va_start(v, szFormat);
	vsnprintf(sz, sizeof(sz), szFormat, v);
	va_end(v);
	std::lock_guard<std::mutex> hold(g_mx);
	g_log.push_back(sz);
}
std::string SrvCfgStr(const char*) { return std::string(); }   // no options_file: every option at its default

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                       \
	do                                                                 \
	{                                                                  \
		if(c)                                                          \
			++g_pass;                                                  \
		else                                                           \
		{                                                              \
			++g_fail;                                                  \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);        \
		}                                                              \
	} while(0)

static int LogCount(const char* part)
{
	std::lock_guard<std::mutex> hold(g_mx);
	int n = 0;
	for(size_t i = 0; i < g_log.size(); ++i)
		n += g_log[i].find(part) != std::string::npos ? 1 : 0;
	return n;
}

// ---- the fakes ----
static int NoNetwork(ICvGameContext1*) { return 0; }
static SrvLiveApply::Result Applied(SrvLiveApply::Consumer, int, const Vp64Opt::Options&, int, ICvGameContext1*, std::string* what)
{
	*what = "fake applied";
	return SrvLiveApply::kApplied;
}
static const SrvLiveApply::Hooks g_hooks = {NoNetwork, Applied};
const SrvLiveApply::Hooks& SrvLiveApply::ProductionHooks() { return g_hooks; }

struct Offer
{
	int rev, farm, embarks, smoke;
};
static std::vector<Offer> g_offers;
static std::atomic<int> g_inside(0), g_most(0);
static bool g_slow = false;
void SrvLiveOptions::RenderOffer(const Vp64Opt::Options& o, int revision)
{
	const int n = ++g_inside;
	if(n > g_most)
		g_most = n;
	if(g_slow)
		Sleep(1);   // the second thread gets its chance to come in
	{
		std::lock_guard<std::mutex> hold(g_mx);
		const Offer f = {revision, o.value[Vp64Opt::kServerFarmFields], o.value[Vp64Opt::kHiddenEmbarks],
		                 o.value[Vp64Opt::kAircraftDamageSmoke]};
		g_offers.push_back(f);
	}
	--g_inside;
}

static int g_renderNetwork = -1;   // what the renderer was told last (srv_render_options.cpp's own; ticket 5819)
void SrvLiveOptions::RenderSetNetworkGame(bool on) { g_renderNetwork = on ? 1 : 0; }

class FakePreGame : public ICvPreGame1
{
public:
	bool net = false;
	bool isNetworkMultiplayerGame() override { return net; }
	void Destroy() override {}
};
class FakeContext : public ICvGameContext1
{
public:
	FakePreGame game;
	ICvPreGame1* GetPreGame() override { return &game; }
};

static void Post(const Vp64Opt::Options& o, unsigned rev, const char* via = "the proxy")
{
	unsigned char buf[Vp64Opt::kLiveMsgMax];
	const size_t n = Vp64Opt::EncodeLive(o, rev, buf, sizeof(buf));
	SrvLiveOptions::OnMessage(buf, n, via);
}

// what the field of a load takes: -1 = no load was announced
static int TakeFarm(int* before = nullptr)
{
	int rev = -1;
	std::vector<int> had;
	const srvrender::LiveLineGet none = [](const char*) { return std::string(); };   // a session started at 0: no line
	if(!srvrender::LiveNextLoadSlot().take(none, rev, had))
		return -1;
	if(before)
		*before = had[0];
	return srvrender::LiveNextLoadSlot().running(none, 0);
}

static void Slot()   // LiveNextLoad alone, an object of its own
{
	using namespace srvrender;
	for(int first = 0; first <= 1; ++first)   // a start at 0 and at 1
	{
		LiveNextLoad nl;
		Vp64Opt::Options o;
		o.SetDefaults();
		const LiveLineGet start = [first](const char* k) { return std::string(first && std::string(k) == "render_farmfields" ? "1" : ""); };
		int rev = -1;
		std::vector<int> had;
		CHECK(!nl.take(start, rev, had) && rev == -1 && nl.running(start, 0) == first);   // the first field of the process
		for(int k = 1; k <= 3; ++k)   // three loads, each at the other value
		{
			const int was = k & 1 ? first : !first, is = !was;
			o.value[Vp64Opt::kServerFarmFields] = is;
			Vp64Opt::Options seen = o;
			nl.keep(start, seen);   // a revision in play: the running game's value stays
			CHECK(seen.value[Vp64Opt::kServerFarmFields] == was);
			CHECK(!nl.take(start, rev, had));   // the running game's terrain copied again, no load announced
			nl.loadBegins(o, k);
			nl.keep(start, seen);
			CHECK(seen.value[Vp64Opt::kServerFarmFields] == was);   // announced: still the old game until its field
			CHECK(nl.take(start, rev, had) && rev == k && had.size() == 1 && had[0] == was && nl.running(start, 0) == is);
			CHECK(!nl.take(start, rev, had) && nl.running(start, 0) == is);   // once
		}
	}
	// two loads announced before a field came (the first one failed): the newest values
	LiveNextLoad nl;
	Vp64Opt::Options o;
	o.SetDefaults();
	const LiveLineGet start = [](const char*) { return std::string(); };
	int rev = -1;
	std::vector<int> had;
	o.value[Vp64Opt::kServerFarmFields] = 1;
	nl.loadBegins(o, 1);
	o.value[Vp64Opt::kServerFarmFields] = 0;
	nl.loadBegins(o, 2);
	CHECK(nl.take(start, rev, had) && rev == 2 && nl.running(start, 0) == 0);
	// the lookup: every line the proxy writes ("1", none) gets the running game's value, also where the server's own read of the
	// file differs because the file changed between the two reads; a test's own line wins
	for(int line = 0; line <= 1; ++line)
		for(int read = 0; read <= 1; ++read)
			for(int v = 0; v <= 1; ++v)
			{
				const LiveLineGet get = [line](const char* k) {
					return std::string(std::string(k) != "render_farmfields" ? "other" : line ? "1" : "");
				};
				Vp64Opt::Options srv, now;
				srv.SetDefaults();
				srv.value[Vp64Opt::kServerFarmFields] = read;
				now = srv;
				now.value[Vp64Opt::kServerFarmFields] = v;
				const LiveLineGet look = LiveNextLoadLookup(get, srv, now);
				const bool test = line == 1 && read == 0;   // "1" that the option did not ask for: a test's
				CHECK(look("render_farmfields") == (test || v ? "1" : "0") && look("render_cities") == "other");
				LiveNextLoad first;
				CHECK(first.running(get, 0) == line);   // the side the EXE runs with
			}
	CHECK(LiveNextLoadTestLine("0", 1) && LiveNextLoadTestLine("0", 0) && !LiveNextLoadTestLine("", 1));
	// the rows: the options of the table's group, picture only, each with the values 0 and 1 and a key of its own
	const LiveHandOverTable rows = LiveNextLoadRows();
	CHECK(rows.count >= 1);
	for(size_t i = 0; i < rows.count; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition(rows.rows[i].id);
		CHECK(d.live == Vp64Opt::kLiveNextLoad && d.multiplayer == Vp64Opt::kMpPictureOnly && d.minValue == 0 && d.maxValue == 1);
		CHECK(LiveHandOverRows().find(rows.rows[i].id) == nullptr);
	}
}

static void Messages()
{
	SrvOptionsLoad();
	Vp64Opt::Options o = SrvOptions();
	const int farm0 = o.value[Vp64Opt::kServerFarmFields];
	CHECK(farm0 == 0);
	Post(o, 0);
	CHECK(g_offers.size() == 1 && g_offers[0].rev == 0 && TakeFarm() == -1);
	FakeContext ctx;
	CHECK(g_renderNetwork == -1);
	SrvLiveOptions::NoteNetworkGame(&ctx);   // no network game
	CHECK(g_renderNetwork == 0);
	// a revision in play: offered with its value, armed for nothing
	o.value[Vp64Opt::kServerFarmFields] = 1;
	Post(o, 1);
	CHECK(g_offers.size() == 2 && g_offers[1].rev == 1 && g_offers[1].farm == 1 && TakeFarm() == -1);
	SrvLiveOptions::AtDllSafePoint(5, &ctx);
	CHECK(!SrvLiveOptions::DllDue());
	// the same one again: the word that a load begins
	Post(o, 1);
	CHECK(g_offers.size() == 2 && !SrvLiveOptions::DllDue() && LogCount("revision 1 again from the proxy") == 1);
	int had = -1;
	CHECK(TakeFarm(&had) == 1 && had == 0 && TakeFarm() == -1);
	// back to 0 with a revision the server sees only at the load: both messages one after the other
	o.value[Vp64Opt::kServerFarmFields] = 0;
	Post(o, 2);
	Post(o, 2);
	CHECK(g_offers.size() == 3 && TakeFarm(&had) == 0 && had == 1);
	// an older revision: dropped, arms nothing
	o.value[Vp64Opt::kServerFarmFields] = 1;
	Post(o, 1);
	CHECK(g_offers.size() == 3 && TakeFarm() == -1 && LogCount("revision 1 from the proxy is not newer than revision 2") == 1);
	// an option of group A, AircraftDamageSmoke (group D until 5980), is offered at once as before
	o.value[Vp64Opt::kServerFarmFields] = 0;
	const int smoke = o.value[Vp64Opt::kAircraftDamageSmoke] ? 0 : 1;
	o.value[Vp64Opt::kAircraftDamageSmoke] = smoke;
	Post(o, 3);
	CHECK(g_offers.size() == 4 && g_offers[3].smoke == smoke && TakeFarm() == -1);
	// a network game: the farm fields are picture only, so nothing of them is held; what is held stays so in the word
	ctx.game.net = true;
	Sleep(1100);   // the question is asked at most once a second
	SrvLiveOptions::NoteNetworkGame(&ctx);
	CHECK(SrvLiveOptions::NetworkGame() && g_renderNetwork == 1);
	const int embarks = o.value[Vp64Opt::kHiddenEmbarks];
	o.value[Vp64Opt::kServerFarmFields] = 1;
	o.value[Vp64Opt::kHiddenEmbarks] = !embarks;
	Post(o, 4);
	CHECK(g_offers.size() == 5 && g_offers[4].farm == 1 && g_offers[4].embarks == embarks);
	Post(o, 4);
	CHECK(TakeFarm() == 1 && g_offers.size() == 5);
	ctx.game.net = false;
	Sleep(1100);
	SrvLiveOptions::NoteNetworkGame(&ctx);   // the held value now, under the same number: no word of a load
	CHECK(g_renderNetwork == 0);
	CHECK(g_offers.size() == 6 && g_offers[5].rev == 4 && g_offers[5].embarks == !embarks && TakeFarm() == -1);
}

// Two channels at once: the Update's thread sends the revisions, the main thread each number too (as a word of a load, as
// the newest, or too late). Whatever the order, one message at a time, and the offers' numbers only grow.
static void TwoThreads()
{
	g_offers.clear();
	g_most = 0;
	g_slow = true;
	static const int from = 5, to = 160;   // static: MSVC (the ASan build) wants them captured otherwise, clang warns if they are
	Vp64Opt::Options o = SrvOptions();
	auto send = [&o](const char* via) {
		for(int r = from; r <= to; ++r)
		{
			Vp64Opt::Options mine = o;
			mine.value[Vp64Opt::kServerFarmFields] = r & 1;
			Post(mine, (unsigned)r, via);
		}
	};
	std::thread a(send, "channel 0"), b(send, "channel 1");
	a.join();
	b.join();
	g_slow = false;
	CHECK(g_most == 1);
	bool grow = !g_offers.empty() && g_offers.back().rev == to, right = true;
	for(size_t i = 0; i < g_offers.size(); ++i)
	{
		grow = grow && (i == 0 || g_offers[i].rev > g_offers[i - 1].rev);
		right = right && g_offers[i].farm == (g_offers[i].rev & 1);
	}
	CHECK(grow);
	CHECK(right);
	CHECK((int)g_offers.size() == to - from + 1);   // every number once
	o.value[Vp64Opt::kServerFarmFields] = to & 1;
	Post(o, (unsigned)to);
	CHECK(TakeFarm() == (to & 1));
}

int main()
{
	SrvLiveApply::SetHooksForTest(&g_hooks);
	Slot();
	Messages();
	TwoThreads();
#if defined(LIVE_OPTIONS_TEST_INJECT_FAIL)
	CHECK(false);   // the runner's negative test: this binary must fail
#endif
	printf("live-options host test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
