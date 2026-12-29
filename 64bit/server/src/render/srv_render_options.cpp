// srv_render_options.cpp - the renderer's view of the patch's options file (issue 3308): [Renderer]
// BakedTileCameraRadius from SrvOptions() (server/src/srv_options.h, one-off 9042), which the server read once at its
// start from server.cfg options_file= (the proxy writes that line at every mode=on boot).
//
// Issue 3312: options/include is on the render units' include path (build_server.py RENDER_INCLUDES,
// build_render_tests.py INCLUDES), so the server's own header is included by name.
// No DLL header: srv_options.h and options/ include nothing of the fork.
//
// Ticket 0674: the render_config key render_fow_mask_window (srv_render_host.h), parsed here for ParseHostConfig.
#include "srv_residency_source.h"
#include "srv_render_host.h"
#include "srv_options.h"
#include "srv_render_common.h"   // ticket 5668: RNote
#include <windows.h>   // ticket 5643: GetEnvironmentVariableA; ticket 5668
#include <stdio.h>
#include <string.h>
#include <string>

namespace srvrender {

int RenderOptionBakedTileCameraRadius() { return SrvOptions().BakedTileCameraRadius(); }

namespace {
int g_fowMaskWindow = kFowMaskWindowCamera;   // ticket 0674: render_fow_mask_window as ParseHostConfig read it last
}

bool ParseRenderFowMaskWindow(const std::string& value, std::string& why)
{
	if(value.empty() || value == "camera")
	{
		g_fowMaskWindow = kFowMaskWindowCamera;
		return true;
	}
	if(value == "pair")
	{
		g_fowMaskWindow = kFowMaskWindowPair;
		return true;
	}
	why = "render_fow_mask_window=" + value + ": camera or pair";
	return false;
}

int RenderFowMaskWindowOption() { return g_fowMaskWindow; }
}  // namespace srvrender

// Ticket 5668: the render half of SrvLiveOptions (srv_options.h). OnMessage (srv_options.cpp, server.exe only) offers each
// new revision; the render thread takes the newest one before it draws a new frame (DrawFrame), so a frame is drawn with
// one revision throughout and a revision belongs to the frame id it starts at (D242). A redraw of the frame id drawn last
// keeps that frame's revision. Nothing reads these values yet (tickets 5670, 5671).
namespace
{
struct RenderLiveCs
{
	CRITICAL_SECTION cs;
	RenderLiveCs() { InitializeCriticalSection(&cs); }
	~RenderLiveCs() { DeleteCriticalSection(&cs); }
};
RenderLiveCs g_rl;
Vp64Opt::Options g_rlOffered;            // the newest revision offered (under g_rl.cs)
int g_rlOfferedRev = -1;
volatile LONG g_rlDue = 0;
// the render thread's
Vp64Opt::Options g_rlInForce;
int g_rlRev = -1;
long long g_rlFrom = -1, g_rlLastFrame = 0;
bool g_rlInit = false, g_rlHaveFrame = false;
volatile LONG g_rlNetwork = 0;   // ticket 5819

void RenderLiveInit()
{
	if (g_rlInit) return;
	g_rlInForce = SrvOptions();
	g_rlInit = true;
}

// "[Section] Key a -> b (group), ..." of what differs (a local copy of vp64_ini_writer.h DescribeChanges: the render
// test programs link vp64_options.cpp only)
std::string Changes(const Vp64Opt::Options& a, const Vp64Opt::Options& b)
{
	std::string s;
	char one[256];
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (a.value[i] != b.value[i])
		{
			const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
			snprintf(one, sizeof(one), "%s[%s] %s %d -> %d (%s)", s.empty() ? "" : ", ", d.section, d.key, a.value[i],
			         b.value[i], Vp64Opt::LiveGroupLetter(d.live));
			s += one;
		}
	for (int i = 0; i < Vp64Opt::kTextCount; ++i)
		if (strcmp(a.text[i], b.text[i]) != 0)
		{
			const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)i);
			snprintf(one, sizeof(one), "%s[%s] %s \"%s\" -> \"%s\" (%s)", s.empty() ? "" : ", ", d.section, d.key, a.text[i],
			         b.text[i], Vp64Opt::LiveGroupLetter(d.live));
			s += one;
		}
	return s.empty() ? std::string("no value changed") : s;
}
}  // namespace

namespace SrvLiveOptions
{
void RenderOffer(const Vp64Opt::Options& o, int revision)
{
	EnterCriticalSection(&g_rl.cs);
	g_rlOffered = o;
	g_rlOfferedRev = revision;
	LeaveCriticalSection(&g_rl.cs);
	InterlockedExchange(&g_rlDue, 1);
}

void RenderSetNetworkGame(bool on) { InterlockedExchange(&g_rlNetwork, on ? 1 : 0); }
bool RenderNetworkGame() { return g_rlNetwork != 0; }

void AtRenderFrame(long long frameId)
{
	if (g_rlHaveFrame && frameId == g_rlLastFrame) return;   // a redraw of the same frame keeps its revision
	g_rlHaveFrame = true;
	g_rlLastFrame = frameId;
	if (!g_rlDue || InterlockedExchange(&g_rlDue, 0) == 0) return;
	RenderLiveInit();
	EnterCriticalSection(&g_rl.cs);
	const Vp64Opt::Options next = g_rlOffered;
	const int rev = g_rlOfferedRev;
	LeaveCriticalSection(&g_rl.cs);
	const std::string line = Changes(g_rlInForce, next);
	g_rlInForce = next;
	g_rlRev = rev;
	g_rlFrom = frameId;
	srvrender::RNote("options: live: revision %d in force for the renderer from frame %lld: %s (ticket 5668)", rev, frameId,
	                 line.c_str());
}

const Vp64Opt::Options& Render(int* revision, long long* fromFrame)
{
	RenderLiveInit();
	if (revision) *revision = g_rlRev;
	if (fromFrame) *fromFrame = g_rlFrom;
	return g_rlInForce;
}
}  // namespace SrvLiveOptions

namespace srvrender
{

// ticket 5643 (srv_residency_source.h): render_bake_fresh_first as ParseHostConfig read it last (-1 = absent)
namespace {
int g_bakeFreshFirst = -1;
}

bool ParseRenderBakeFreshFirst(const std::string& value, std::string& why)
{
	if(value.empty())
	{
		g_bakeFreshFirst = -1;
		return true;
	}
	if(value == "0" || value == "1" || value == "2")
	{
		g_bakeFreshFirst = value[0] - '0';
		return true;
	}
	why = "render_bake_fresh_first=" + value + ": 0, 1 or 2";
	return false;
}

int RenderBakeFreshFirst(const char** source, const char** bad)
{
	if(bad)
		*bad = nullptr;
	if(g_bakeFreshFirst >= 0)
	{
		if(source)
			*source = "render_bake_fresh_first";
		return g_bakeFreshFirst;
	}
	char e[8] = {};
	const DWORD k = GetEnvironmentVariableA("C5_RENDER_BAKE_FRESH_FIRST", e, sizeof(e));
	if(k == 1 && e[0] >= '0' && e[0] <= '2')
	{
		if(source)
			*source = "C5_RENDER_BAKE_FRESH_FIRST";
		return e[0] - '0';
	}
	if(k > 0 && bad)
		*bad = "C5_RENDER_BAKE_FRESH_FIRST";
	if(k == 0 && SrvOptions().BakeFreshFirst() != 0)   // ticket 5645: the start's value (group E)
	{
		if(source)
			*source = "[Performance] BakeFreshFirst";
		return 1;
	}
	if(source)
		*source = "the default";
	return 0;
}

const char* RenderFowMaskWindowName(int option) { return option == kFowMaskWindowPair ? "pair" : "camera"; }

// Ticket 0793: render_fow_overlay_history (declared in srv_render_scene.h, repeated here so that this unit does not take
// the scene's header and its include paths into every builder that compiles it)
bool ParseRenderFowOverlayHistory(const std::string& value, std::string& why);
bool RenderFowOverlayHistoryOption();
const char* RenderFowOverlayHistoryName(bool on);
namespace {
bool g_fowOverlayHistory = true;
}

bool ParseRenderFowOverlayHistory(const std::string& value, std::string& why)
{
	if(value.empty() || value == "1")
	{
		g_fowOverlayHistory = true;
		return true;
	}
	if(value == "0")
	{
		g_fowOverlayHistory = false;
		return true;
	}
	why = "render_fow_overlay_history=" + value + ": 1 or 0";
	return false;
}

bool RenderFowOverlayHistoryOption() { return g_fowOverlayHistory; }

const char* RenderFowOverlayHistoryName(bool on) { return on ? "1" : "0"; }

}  // namespace srvrender
