// test_scene_units_moorleave.inc - ticket 5502 (fork #60 again, epic 0042; research/05-graphics-composition/
// unit-server-scene.md 24): a walking unit's drawn heading follows the root the frame draws, and an extra's last heading
// hands over to the walk's yaw (UnitsCore::setExtraRootTrack, TrackWalkRoots, WalkFacings::extraHeadings). Written
// 2026-12-11 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_afterwalk.inc
// (its AfterWalkRig) and test_scene_units_moveend.inc; its cases are the moorleave_* rows of kCases.
//
// The rig: UnitsCore + AnimFeed in mode exe (AfterWalkRig, 5176's move timing on as in the product) with a stand-in for the
// extras module (this test does not link server/src/extras/units/) and a WalkFacings fed in AnimRunner::apply's order
// (follow, holdWalks, TrackWalkRoots, advance at the default rate), the drawn yaw read as the host draws it (fillFigures'
// facing, MergeWalkTurns' composition with an extra's heading).
namespace t5502 {

const float kPi = 3.14159265358979323846f;
const float kInner = 29.0f;                     // the hex's inner radius (a neighbour's centre 2 inner = 58 units away)
const float kCx = 100.0f, kCy = 100.0f;         // the city's (port plot 23's) centre
const float kSx = kCx, kSy = kCy - 1.2f * kInner;   // the slot: look (a) on the south side at 1.2 inner
const float kSlotYaw = kPi;                     // bow to the city (north): facing 90 degrees + 90 (the seam's yaw)
const float kStep = 3.625f;                     // world units per EXE frame (16 frames a plot)

// What the stand-in does (each a shape of a real extra, srv_unit_*.cpp)
enum class Mode
{
	Moored,       // ShipsMoored (5247): at its slot with the slot's yaw at rest and in the walk's hold, then the fade out of the
	              // port with no heading: the EXE's root + w (S - C), w = 1 - |R - C| / (2 inner), 0 below 0.02
	MooredGap,    // as Moored, but no heading in the walk's hold (a frame between the last heading and the first position)
	Flight,       // RebaseFlights / InterceptPatrol: a root and a heading on every frame of the walk
	RestRoot,     // FixUnitPlacement: a root (no heading) only at rest, nothing while the unit walks
	Garrison      // GarrisonVisible look (a): at the south edge with a heading at rest and within 0.02 inner of the centre;
	              // nothing while walking (no fade)
};

struct StandIn : UnitsExtras
{
	Mode mode = Mode::Moored;
	float garrisonYaw = 0.0f;
	void setLog(UnitsExtrasLogFn, void*) override {}
	void configure(const Vp64Opt::Options&, bool) override {}
	bool anyOn() const override { return true; }
	size_t inEffect() const override { return 1; }
	void onBatch(const SrvFeed::Batch&) override {}
	void beginFrame(const UnitExtrasFrame&) override {}
	bool animating() const override { return false; }
	void countsText(char* out, size_t n) const override
	{
		if(n)
			out[0] = 0;
	}
	void unit(const UnitExtraUnit& u, UnitOverride& io) override
	{
		if(!u.rec || u.rec->id != 1001)
			return;
		const bool port = u.rec->plot == 23;   // the record still on the port: at rest
		const float rx = u.hasRoot ? u.rootX : kCx, ry = u.hasRoot ? u.rootY : kCy;   // the scene holds a walk at C
		const float d = std::hypot(rx - kCx, ry - kCy);
		switch(mode)
		{
		case Mode::Moored:
		case Mode::MooredGap:
		{
			const float w0 = 1.0f - d / (2.0f * kInner);
			const float w = w0 < 0.02f ? 0.0f : w0 > 1.0f ? 1.0f : w0;
			if(w <= 0)
				return;
			io.root = true;
			io.rootX = rx + w * (kSx - kCx);
			io.rootY = ry + w * (kSy - kCy);
			if(port || (!u.hasRoot && mode == Mode::Moored))
			{
				io.heading = true;   // at rest, and waiting for the walk's first position
				io.yaw = kSlotYaw;
			}
			return;
		}
		case Mode::Flight:
			if(port)
				return;
			io.root = true;
			io.rootX = rx;
			io.rootY = ry + 20.0f;   // off the EXE's root, as a flight's path is
			io.heading = true;
			io.yaw = 0.25f * kPi;
			return;
		case Mode::RestRoot:
			if(port && !u.hasRoot)
			{
				io.root = true;
				io.rootX = kCx + 3.0f;
				io.rootY = kCy - 2.0f;
			}
			return;
		case Mode::Garrison:
			if(u.hasRoot && d > 0.02f * kInner)
				return;   // walking: nothing (the garrison's Walking)
			io.root = true;
			io.rootX = kCx;
			io.rootY = kCy - 0.9f * kInner;
			io.heading = true;
			io.yaw = garrisonYaw;
			return;
		}
	}
};

struct Frame
{
	double yaw = 999;          // the drawn yaw (degrees, the placement's convention)
	bool hasRoot = false;      // the drawn unit's root (UnitInput::has_root)
	float x = 0, y = 0;
	bool exeRoot = false;      // the core has the EXE's root
	float ex = 0, ey = 0;
	bool tracked = false;      // UnitsCore::trackRootOf noted a root this frame
	bool extraHeading = false;
	bool walking = false;      // WalkFacings walks it
};

struct Run
{
	std::vector<Frame> frames;
	size_t holdFrame = 0, firstPosFrame = 0, plot1Frame = 0;   // indexes into frames
	uint64_t handOvers = 0;
	std::string why;
};

// One walk C -> N (plot 24, east) -> N2 (plot 25) of 2 x 16 EXE positions, then its arrival. on: the core's default
// (setExtraRootTrack, on); off: setExtraRootTrack(false).
bool Walk(Mode mode, bool on, Run& out, float garrisonYaw = 0.0f)
{
	StandIn x;   // outlives the core that points at it
	x.mode = mode;
	x.garrisonYaw = garrisonYaw;
	AfterWalkRig r{true, true};
	r.af.setMoveWaitsFirstPos(true);   // ticket 5176: the product's default
	r.core.setExtras(&x);
	if(!on)
		r.core.setExtraRootTrack(false);   // on: the build's default (an OFF build runs main's rule here: the failing-first run)
	WalkFacings wf;
	wf.follow(r.f);   // the rig's create (facing 4)
	wf.advance(0, nullptr);
	auto step = [&](const SrvFeed::Batch* b) {
		r.step(b);
		wf.follow(r.f);
		std::vector<int64_t> held;
		r.af.heldWalkUnits(held);
		if(!held.empty())
			wf.holdWalks(held);
		TrackWalkRoots(wf, r.core);
		wf.advance(r.f.dt, nullptr);
		for(cu::UnitScene& sc : r.bf.copies)
			wf.apply(sc);
		MergeWalkTurns(wf, r.bf, false);
		Frame fr;
		const cu::UnitInput* u = UnitOf(r.bf, 1001);
		if(u)
		{
			auto xi = r.bf.xforms.find(kTurnKey);
			fr.yaw = xi != r.bf.xforms.end() && xi->second.heading ? TurnDeg(xi->second.yaw) : TurnDeg(cu::facingYaw(u->facing));
			fr.hasRoot = u->has_root;
			fr.x = u->root_x;
			fr.y = u->root_y;
		}
		float z = 0, tx = 0, ty = 0, yw = 0;
		fr.exeRoot = r.core.rootOf(0, 1001, fr.ex, fr.ey, z);
		fr.tracked = r.core.trackRootOf(0, 1001, tx, ty);
		fr.extraHeading = r.core.extraYawOf(0, 1001, yw);
		fr.walking = wf.walking() != 0;
		out.frames.push_back(fr);
	};
	step(nullptr);   // at rest in port
	step(nullptr);
	// the walk: the DLL moves the record to the walk's end at once (5247's cause (1)), its facing the end's (east)
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m = MoveBatch(2, 0, 1001, 25);
	step(&m);
	out.holdFrame = out.frames.size() - 1;
	step(nullptr);   // still waiting for the EXE's first position
	uint32_t seq = 3;
	int exeFrame = 1;
	float ex = kCx;
	for(int k = 0; k <= 32; ++k)   // the first position at C, then 32 steps east to N2
	{
		SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame++, 1), Pos(seq + 1, 0, 1001, ex, kCy, 2)});
		seq += 2;
		step(&p);
		if(k == 0)
			out.firstPosFrame = out.frames.size() - 1;
		if(k == 16)
			out.plot1Frame = out.frames.size() - 1;
		ex += kStep;
	}
	ex -= kStep;
	SrvFeed::Batch a = BatchOf({Mark(seq, exeFrame, 1), Pos(seq + 1, 0, 1001, ex, kCy, 2, true)});
	step(&a);
	step(nullptr);
	out.handOvers = wf.turnCounters().handOvers;
	return true;
}

// The drawn motion's yaw (degrees, heading + 90) from frame i - 1 to i; false when either has no root or the step is short
bool MotionYaw(const Run& r, size_t i, double& yaw)
{
	if(i == 0 || i >= r.frames.size() || !r.frames[i].hasRoot || !r.frames[i - 1].hasRoot)
		return false;
	const double dx = r.frames[i].x - r.frames[i - 1].x, dy = r.frames[i].y - r.frames[i - 1].y;
	if(std::sqrt(dx * dx + dy * dy) < 1.0)
		return false;
	yaw = std::atan2(dy, dx) * 180.0 / kTurnPi + 90.0;
	return true;
}

std::string Yaws(const Run& r, size_t from, size_t to)
{
	std::string s;
	for(size_t i = from; i < to && i < r.frames.size(); ++i)
	{
		double m = 0;
		char b[48];
		snprintf(b, sizeof(b), " %d/%s", (int)std::lround(r.frames[i].yaw),
		         MotionYaw(r, i, m) ? std::to_string((int)std::lround(m)).c_str() : "-");
		s += b;
	}
	return s;
}

}  // namespace t5502

// (1) the failing-first case: a moored ship leaving its port turns at its rate from its moored heading to the way it is drawn
// moving and sails bow first along the slot -> next plot line, then on the EXE's path; main slides 31 degrees sideways
bool CaseMoorLeaveTurns()
{
	using namespace t5502;
	Run on, off;
	if(!Walk(Mode::Moored, true, on) || !Walk(Mode::Moored, false, off))
		return false;
	g_fail.clear();
	printf("    moorleave on  (drawn/motion yaw from the hold):%s\n", Yaws(on, on.holdFrame, on.plot1Frame + 4).c_str());
	printf("    moorleave off (drawn/motion yaw from the hold):%s\n", Yaws(off, off.holdFrame, off.plot1Frame + 4).c_str());
	// the drawn yaws first (what the player sees; on an OFF build these fail): the hold at the slot with the moored heading in
	// both (the extra's heading); the first position keeps it (the hand-over), no snap to the facing the ship had in the city
	EXPECT(DegDiff(on.frames[on.holdFrame].yaw, 180.0) < 0.5 && DegDiff(off.frames[off.holdFrame].yaw, 180.0) < 0.5);
	const Frame& f0 = on.frames[on.firstPosFrame];
	EXPECT(DegDiff(f0.yaw, 180.0) < 0.5);
	// the fade: the drawn motion runs 31 degrees off the EXE's east (121 against 90); after the turn (59 degrees, 2 frames at
	// the default rate) the drawn yaw is within 5 degrees of the drawn motion on every frame up to the next plot
	size_t checked = 0;
	for(size_t i = on.firstPosFrame + 3; i < on.plot1Frame; ++i)
	{
		double m = 0;
		EXPECT(MotionYaw(on, i, m) && std::fabs(m - 121.0) < 1.0);
		EXPECT(DegDiff(on.frames[i].yaw, m) < 5.0);
		checked++;
	}
	EXPECT(checked >= 12);
	// the core's notes behind them
	EXPECT(on.frames[on.holdFrame].extraHeading && !on.frames[on.holdFrame].tracked);
	EXPECT(f0.exeRoot && !f0.extraHeading && f0.tracked && on.handOvers == 1);
	for(size_t i = on.firstPosFrame + 3; i < on.plot1Frame; ++i)
		EXPECT(on.frames[i].tracked);
	// past the next plot's centre (the fade over): on the EXE's path, east
	for(size_t i = on.plot1Frame + 2; i < on.plot1Frame + 12; ++i)
		EXPECT(!on.frames[i].tracked && DegDiff(on.frames[i].yaw, 90.0) < 0.5);
	// main's rule (off): the yaw on the EXE's tangent (90) while the drawn motion runs at 121: the sideways slide of fork #60
	EXPECT(DegDiff(off.frames[off.firstPosFrame].yaw, 180.0) > 10.0 && off.handOvers == 0);
	size_t slid = 0;
	for(size_t i = off.firstPosFrame + 4; i < off.plot1Frame; ++i)
	{
		double m = 0;
		EXPECT(MotionYaw(off, i, m) && !off.frames[i].tracked);
		slid += DegDiff(off.frames[i].yaw, m) > 25.0 ? 1 : 0;
	}
	EXPECT(slid >= 10);
	return true;
}

// (2) setExtraRootTrack(false) is main's rule: nothing noted, no hand-over (the off arm's frames above), and a new core's
// default is on
bool CaseMoorLeaveOff()
{
	using namespace t5502;
	{
		FakePort port;
		UnitsCore core(port, Log);
		EXPECT(core.extraRootTrack());
	}
	Run off;
	if(!Walk(Mode::Moored, false, off))
		return false;
	g_fail.clear();
	for(const Frame& f : off.frames)
		EXPECT(!f.tracked && !f.extraHeading);
	EXPECT(off.handOvers == 0);
	return true;
}

// (3) a gap: the extra's heading ends a frame before the walk's first position (no EXE root in that frame): its yaw is not
// taken (no stale heading), the first position draws what main draws
bool CaseMoorLeaveGap()
{
	using namespace t5502;
	Run on, off;
	if(!Walk(Mode::MooredGap, true, on) || !Walk(Mode::MooredGap, false, off))
		return false;
	g_fail.clear();
	EXPECT(!on.frames[on.holdFrame].extraHeading && !on.frames[on.holdFrame].exeRoot);
	EXPECT(on.handOvers == 0);
	EXPECT(DegDiff(on.frames[on.firstPosFrame].yaw, off.frames[off.firstPosFrame].yaw) < 0.01);
	return true;
}

// (4) flights (a root and a heading on every walking frame) and roots at rest are not tracked: every drawn yaw as main's
bool CaseMoorLeaveFlightRest()
{
	using namespace t5502;
	for(Mode mode : {Mode::Flight, Mode::RestRoot})
	{
		Run on, off;
		if(!Walk(mode, true, on) || !Walk(mode, false, off))
			return false;
		g_fail.clear();
		EXPECT(on.frames.size() == off.frames.size() && on.handOvers == 0);
		for(size_t i = 0; i < on.frames.size(); ++i)
		{
			EXPECT(!on.frames[i].tracked);
			EXPECT(DegDiff(on.frames[i].yaw, off.frames[i].yaw) < 0.01);
		}
		if(mode == Mode::RestRoot)
			EXPECT(on.frames[0].hasRoot && std::fabs(on.frames[0].x - (kCx + 3.0f)) < 0.01f && !on.frames[0].exeRoot);
	}
	return true;
}

// (5) GarrisonVisible look (a): a heading at rest, none once the unit walks (no root of its own then): the drawn yaw
// starts at the garrison's heading and turns at the unit's rate to the walk's tangent (main: from the facing it had)
bool CaseMoorLeaveGarrison()
{
	using namespace t5502;
	Run on, off;
	if(!Walk(Mode::Garrison, true, on, 0.0f) || !Walk(Mode::Garrison, false, off, 0.0f))
		return false;
	g_fail.clear();
	printf("    moorleave garrison on :%s\n    moorleave garrison off:%s\n", Yaws(on, on.firstPosFrame, on.firstPosFrame + 5).c_str(),
	       Yaws(off, off.firstPosFrame, off.firstPosFrame + 5).c_str());
	// the first position at C: still placed (its heading); the next one walks: the hand-over in that frame
	EXPECT(on.frames[on.firstPosFrame].extraHeading && DegDiff(on.frames[on.firstPosFrame].yaw, 0.0) < 0.5);
	const Frame& f1 = on.frames[on.firstPosFrame + 1];
	EXPECT(!f1.extraHeading && !f1.tracked && on.handOvers == 1);
	EXPECT(DegDiff(f1.yaw, 0.0) < 34.0);   // one frame's turn from the garrison's heading at most (33.4 degrees at 17.5 rad/s)
	EXPECT(DegDiff(off.frames[off.firstPosFrame + 1].yaw, 0.0) > 40.0 && off.handOvers == 0);
	// on: 33, 66, then on the tangent (90) from the third walking frame; off: the half turn from west takes 6 frames
	for(size_t i = on.firstPosFrame + 3; i < on.plot1Frame; ++i)
		EXPECT(DegDiff(on.frames[i].yaw, 90.0) < 0.5);
	for(size_t i = off.firstPosFrame + 7; i < off.plot1Frame; ++i)
		EXPECT(DegDiff(off.frames[i].yaw, 90.0) < 0.5);
	return true;
}
