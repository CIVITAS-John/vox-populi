// server/tests/render/landmarks/store_note_test.cpp - ticket 5976: the model store's line about instances the drawn tap
// lacked at a still camera (0789, R3) is a plain line for the few frames of a changeover, a load or a camera jump, and
// LOUD when it lasts, when it comes again and again, and for a cut tap. Drives the layer's own rule
// (srv_model_store_note.h, what srv_model_layer_c5r.cpp's noteStore calls per frame and pass) with frames and times.
//
//   store_note_test <case>     cases: see main; selftest_fail is the runner's negative
// Prints "CASE <case> PASS" or FAIL lines and "CASE <case> FAIL"; exit 0 pass, 1 fail, 2 unknown case.
// Written 2026-12-22 for this repository (GPL-3.0-or-later).
#include "landmarks/srv_model_store_note.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using srvmodels::StoreNote;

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

// A pass drawn at a steady frame rate
struct Pass
{
	StoreNote note;
	double ms = 5000.0, step;
	std::vector<std::string> lines;
	explicit Pass(double fps = 60.0) : step(1000.0 / fps) {}
	void draw(int frames, uint32_t absent, uint32_t cut = 0, bool still = true)
	{
		for(int i = 0; i < frames; ++i, ms += step)
		{
			const std::string l = note.frame("scene", absent, cut, still, ms);
			if(!l.empty())
				lines.push_back(l);
		}
	}
	void seconds(double s, uint32_t absent = 0) { draw((int)(s * 1000.0 / step + 0.5), absent); }
	int loud() const
	{
		int n = 0;
		for(const std::string& l : lines)
			n += l.compare(0, 5, "LOUD:") == 0 ? 1 : 0;
		return n;
	}
	bool has(const char* part) const
	{
		for(const std::string& l : lines)
			if(l.find(part) != std::string::npos)
				return true;
		return false;
	}
};

// 5674's run3a: six switches about 25 s apart, 1 or 2 frames each: no LOUD line, all counted
void Changeover()
{
	Pass p;
	for(int i = 0; i < 6; ++i)
	{
		p.seconds(25);
		p.draw(2, 7);
	}
	CHECK(p.loud() == 0);
	CHECK(p.lines.size() == 6);   // the plain line stays in the log
	CHECK(p.note.still() == 12 && p.note.bridged() == 12);
	CHECK(p.has("models: the scene pass's store drew 7 instance(s)") && p.has("totals: 11 such frames"));
	CHECK(!p.has("should have held"));
}

// The load: 13 frames in a row (the most seen), and 30 (0792's INCOMPLETE taps of one sweep)
void Load()
{
	for(int n : {13, 30})
	{
		Pass p(30);
		p.draw(n, 402);
		p.seconds(20);
		CHECK(p.loud() == 0 && p.note.still() == (uint64_t)n);
	}
}

// Absent without an end: LOUD once past the limit, then at most every 10 s, at every frame rate; quiet up to the limit
void Lasts()
{
	for(double fps : {30.0, 60.0, 144.0})
	{
		Pass p(fps);
		p.draw(StoreNote::kLasts, 3);
		CHECK(p.loud() == 0);
		p.draw(1, 3);
		CHECK(p.loud() == 1);
		CHECK(!p.lines.empty() && p.lines.back().find("61 still frames in a row") != std::string::npos);
		CHECK(p.has("should have held"));
		p.seconds(9.5, 3);
		CHECK(p.loud() == 1);
		p.seconds(1, 3);
		CHECK(p.loud() == 2);
		p.seconds(20, 3);
		CHECK(p.loud() == 4);
		CHECK(p.note.still() == p.note.bridged() && p.note.still() > (uint64_t)(30 * fps));
	}
	// a frame that lacks nothing ends the row
	Pass p;
	p.draw(StoreNote::kLasts, 3);
	p.draw(1, 0);
	p.draw(StoreNote::kLasts, 3);
	CHECK(p.loud() == 0);
}

// Frames of a moving camera are bridged, not still: they are no line, and they do not hide a row that goes on
void CameraJump()
{
	Pass p;
	p.draw(300, 40, 0, false);
	CHECK(p.lines.empty() && p.note.bridged() == 300 && p.note.still() == 0);
	p.draw(2, 40);   // the first still frames after the jump
	p.seconds(5);
	CHECK(p.loud() == 0 && p.note.still() == 2);
	Pass q;
	for(int i = 0; i < 31; ++i)
	{
		q.draw(2, 5);
		q.draw(3, 5, 0, false);
	}
	CHECK(q.loud() == 1);   // 62 still frames, none without absent instances
}

// A cut tap is LOUD at its first frame, whatever was said before, then at most every 10 s; a moving camera: counted only
void CutTap()
{
	Pass p;
	p.draw(1, 4);
	CHECK(p.loud() == 0);
	p.draw(1, 0, 900);
	CHECK(p.loud() == 1 && p.has("cut tap 900): the tap was cut"));
	p.seconds(1);
	p.draw(5, 0, 900);
	CHECK(p.loud() == 1);
	p.seconds(10);
	p.draw(1, 0, 900);
	CHECK(p.loud() == 2 && p.note.still() == 8);
	Pass q;
	q.draw(5, 0, 900, false);
	CHECK(q.lines.empty() && q.note.bridged() == 5);
}

// One frame every few seconds for ever: LOUD within a minute at every 3 s; every 5 s is only in the plain lines and the
// totals (the limit of this rule)
void NowAndThen()
{
	Pass p;
	for(int i = 0; i < 16; ++i)
	{
		p.draw(1, 1);
		p.seconds(3);
	}
	CHECK(p.loud() == 0);
	p.draw(1, 1);
	CHECK(p.loud() == 1 && p.has("over 16 times in a minute"));
	for(int i = 0; i < 20; ++i)
	{
		p.seconds(3);
		p.draw(1, 1);
	}
	CHECK(p.loud() == 6);   // 60 s more: every 12 s (the first row past the 10 s)
	Pass q;
	for(int i = 0; i < 100; ++i)
	{
		q.draw(1, 1);
		q.seconds(5);
	}
	CHECK(q.loud() == 0 && q.lines.size() == 50 && q.note.still() == 100);
	Pass flicker;   // every other frame: LOUD after half a second
	for(int i = 0; i < 17; ++i)
	{
		flicker.draw(1, 1);
		flicker.draw(1, 0);
	}
	CHECK(flicker.loud() == 1);
}

}   // namespace

int main(int argc, char** argv)
{
	const char* c = argc > 1 ? argv[1] : "";
	if(!std::strcmp(c, "changeover"))
		Changeover();
	else if(!std::strcmp(c, "load"))
		Load();
	else if(!std::strcmp(c, "lasts"))
		Lasts();
	else if(!std::strcmp(c, "camera_jump"))
		CameraJump();
	else if(!std::strcmp(c, "cut_tap"))
		CutTap();
	else if(!std::strcmp(c, "now_and_then"))
		NowAndThen();
	else if(!std::strcmp(c, "selftest_fail"))
		CHECK(false);
	else
	{
		std::printf("unknown case '%s'\n", c);
		return 2;
	}
	std::printf("CASE %s %s\n", c, g_fails ? "FAIL" : "PASS");
	return g_fails ? 1 : 0;
}
