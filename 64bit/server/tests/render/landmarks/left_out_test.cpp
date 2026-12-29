// server/tests/render/landmarks/left_out_test.cpp - ticket 5862 (D377): a model file the server leaves out because one of
// its textures does not load is named once, LOUD, with the texture; the count of prepare failures is as before.
//
// Drives the layer's own prepare step (srv_model_left_out.h PrepareModelFile, what srv_model_layer_c5r.cpp's prepare loop
// calls for each file) with a stand-in for ModelRenderer::prepare that fails one file the way the real one does for a
// texture that does not load (render/src/landmarks/draw.cpp: "<gr2>: texture <name> not drawable", Err::NotFound).
// The layer's loop runs over the library twice, as it does for two devices (setDevice prepares every file again).
//
//   left_out_test <case>     cases: one_bad_texture, broken_install, selftest_fail
// Prints "CASE <case> PASS" or FAIL lines and "CASE <case> FAIL"; exit 0 pass, 1 fail, 2 unknown case.
// Written 2026-12-20 for this repository (GPL-3.0-or-later).
#include "landmarks/srv_model_left_out.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using srvmodels::ModelLeftOut;
using srvmodels::PrepareModelFile;

namespace {

int g_fails = 0;
#define CHECK(c)                                                                                                         \
	do                                                                                                                   \
	{                                                                                                                    \
		if(!(c))                                                                                                         \
		{                                                                                                                \
			std::printf("FAIL line %d: %s\n", __LINE__, #c);                                                             \
			g_fails++;                                                                                                   \
		}                                                                                                                \
	} while(0)

// A stand-in library: the files' names and, per file, the texture that does not load ("" = all load)
struct Library
{
	std::vector<std::string> gr2;
	std::vector<std::string> badTexture;
};

c5r::Status StandInPrepare(const Library& lib, uint32_t f)
{
	if(lib.badTexture[f].empty())
		return c5r::Status::Ok();
	return c5r::Status::fail(c5r::Err::NotFound, lib.gr2[f] + ": texture " + lib.badTexture[f] + " not drawable");
}

// The layer's prepare loop (srv_model_layer_c5r.cpp C5rLayer::prepare) over every file once, as after one setDevice
std::vector<bool> PrepareAll(const Library& lib, uint32_t& failed, ModelLeftOut& leftOut, std::vector<std::string>& notes)
{
	std::vector<bool> prepared(lib.gr2.size(), false);
	for(uint32_t f = 0; f < lib.gr2.size(); ++f)
		if(PrepareModelFile(
		       f, lib.gr2[f], [&lib](uint32_t x) { return StandInPrepare(lib, x); }, failed, leftOut,
		       [&notes](const std::string& l) { notes.push_back(l); }))
			prepared[f] = true;
	return prepared;
}

size_t Count(const std::vector<std::string>& notes, const char* part)
{
	size_t n = 0;
	for(const std::string& s : notes)
		n += s.find(part) != std::string::npos ? 1 : 0;
	return n;
}

void OneBadTexture()
{
	Library lib;
	lib.gr2 = {"ruins1.gr2", "ruins2.gr2", "ruins3.gr2", "barracks.gr2"};
	lib.badTexture = {"", "ruins3_diff.dds", "", ""};
	uint32_t failed = 0;
	ModelLeftOut leftOut;
	std::vector<std::string> notes;
	const std::vector<bool> first = PrepareAll(lib, failed, leftOut, notes);
	const std::vector<bool> second = PrepareAll(lib, failed, leftOut, notes);   // a new device: every file again
	CHECK(first == std::vector<bool>({true, false, true, true}));
	CHECK(second == first);
	CHECK(failed == 2);   // the count as before 5862: every failed prepare
	CHECK(notes.size() == 1);
	for(const std::string& n : notes)
		std::printf("note: %s\n", n.c_str());
	if(notes.size() == 1)
	{
		const std::string& l = notes[0];
		CHECK(l.compare(0, 6, "LOUD: ") == 0);
		CHECK(l.find("'ruins2.gr2' is left out") != std::string::npos);
		CHECK(l.find("texture ruins3_diff.dds not drawable") != std::string::npos);
		CHECK(l.find("NotFound") != std::string::npos);
	}
	CHECK(Count(notes, "ruins1.gr2") == 0 && Count(notes, "barracks.gr2") == 0);
	CHECK(leftOut.files() == 1);
}

void BrokenInstall()
{
	// every file fails (a pack missing): kNamed lines that name a file, then one "more" line, and no more after it
	Library lib;
	for(int i = 0; i < 100; ++i)
	{
		lib.gr2.push_back("model" + std::to_string(i) + ".gr2");
		lib.badTexture.push_back("tex" + std::to_string(i) + ".dds");
	}
	uint32_t failed = 0;
	ModelLeftOut leftOut;
	std::vector<std::string> notes;
	PrepareAll(lib, failed, leftOut, notes);
	PrepareAll(lib, failed, leftOut, notes);
	CHECK(failed == 200);
	CHECK(notes.size() == ModelLeftOut::kNamed + 1);
	CHECK(Count(notes, "' is left out") == ModelLeftOut::kNamed);
	CHECK(Count(notes, "more than 32 model files are left out") == 1);
	CHECK(!notes.empty() && notes.back().find("more than") != std::string::npos);
	for(const std::string& n : notes)
		CHECK(n.compare(0, 6, "LOUD: ") == 0);
	CHECK(Count(notes, "'model0.gr2'") == 1 && Count(notes, "texture tex0.dds") == 1);
	CHECK(Count(notes, "'model40.gr2'") == 0);
}

}   // namespace

int main(int argc, char** argv)
{
	if(argc < 2)
	{
		std::printf("usage: left_out_test <case>\n");
		return 2;
	}
	const char* c = argv[1];
	if(!std::strcmp(c, "one_bad_texture"))
		OneBadTexture();
	else if(!std::strcmp(c, "broken_install"))
		BrokenInstall();
	else if(!std::strcmp(c, "selftest_fail"))
		CHECK(false);   // the runner's negative: a failing check fails the case
	else
	{
		std::printf("unknown case %s\n", c);
		return 2;
	}
	std::printf("CASE %s %s\n", c, g_fails ? "FAIL" : "PASS");
	return g_fails ? 1 : 0;
}
