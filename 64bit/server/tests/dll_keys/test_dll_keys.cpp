// test_dll_keys.cpp - ticket 5645: SaveWriteBlocks through SrvDllKeys::Apply, BakeFreshFirst through RenderBakeFreshFirst.
// Built and run by run_dll_keys_test.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_dll_keys.h"
#include "srv_options.h"
#include "srv_residency_source.h"
#include "srv_render_common.h"
#include <windows.h>
#include <stdio.h>
#include <string>

static Vp64Opt::Options g_opt;
const Vp64Opt::Options& SrvOptions() { return g_opt; }
namespace srvrender
{
void RNote(const char*, ...) {}
}

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                \
	do                                                          \
	{                                                           \
		if(c)                                                   \
			++g_pass;                                           \
		else                                                    \
		{                                                       \
			++g_fail;                                           \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
		}                                                       \
	} while(0)

static std::string Var(const char* name)
{
	char v[32] = "";
	return GetEnvironmentVariableA(name, v, sizeof(v)) ? v : "";
}

int main()
{
	const char* const kSave = "VP64_SAVE_WRITE_BLOCKS";
	SetEnvironmentVariableA(kSave, NULL);
	g_opt.SetDefaults();
	std::string line = SrvDllKeys::Apply(g_opt);
	CHECK(Var(kSave).empty());  // off: the DLL's own default
	CHECK(line.find("SaveWriteBlocks = 0: not asked for") != std::string::npos);
	g_opt.value[Vp64Opt::kSaveWriteBlocks] = 1;
	line = SrvDllKeys::Apply(g_opt);
	CHECK(Var(kSave) == "1");
	CHECK(line.find("SaveWriteBlocks = 1: asked for") != std::string::npos && line.find("LOUD") == std::string::npos);
	SetEnvironmentVariableA(kSave, "0");  // a test's variable is kept, both ways
	line = SrvDllKeys::Apply(g_opt);
	CHECK(Var(kSave) == "0" && line.find("kept") != std::string::npos);
	g_opt.value[Vp64Opt::kSaveWriteBlocks] = 0;
	SetEnvironmentVariableA(kSave, "1");
	SrvDllKeys::Apply(g_opt);
	CHECK(Var(kSave) == "1");

	const char* const kBake = "C5_RENDER_BAKE_FRESH_FIRST";
	const char* src = NULL;
	const char* bad = NULL;
	std::string why;
	SetEnvironmentVariableA(kBake, NULL);
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 0 && std::string(src) == "the default" && !bad);
	g_opt.value[Vp64Opt::kBakeFreshFirst] = 1;
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 1 && std::string(src) == "[Performance] BakeFreshFirst" && !bad);
	SetEnvironmentVariableA(kBake, "0");
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 0 && std::string(src) == kBake);
	SetEnvironmentVariableA(kBake, "7");  // a value nobody knows: named, off
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 0 && bad && std::string(bad) == kBake);
	SetEnvironmentVariableA(kBake, "2");
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 2);
	CHECK(srvrender::ParseRenderBakeFreshFirst("0", why));  // server.cfg wins over both
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 0 && std::string(src) == "render_bake_fresh_first");
	CHECK(srvrender::ParseRenderBakeFreshFirst("", why));
	SetEnvironmentVariableA(kBake, NULL);
	CHECK(srvrender::RenderBakeFreshFirst(&src, &bad) == 1);  // the option again
	// group E: a live revision does not change the start's value
	Vp64Opt::Options live = g_opt;
	live.value[Vp64Opt::kBakeFreshFirst] = 0;
	SrvLiveOptions::RenderOffer(live, 1);
	SrvLiveOptions::AtRenderFrame(1);
	CHECK(SrvLiveOptions::Render(NULL, NULL).BakeFreshFirst() == 0 && srvrender::RenderBakeFreshFirst(&src, &bad) == 1);
	printf("test_dll_keys: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
