// src/run_clock.h - a limit counts the waiter's running time, not wall time. Ticket 5789.
//
// A waiter that wakes every tick and counts the time between two of its clock reads counts at most one second per step.
// A longer step is a standstill: the computer slept, or this process was suspended or not run. The peer could not be
// heard during it and, when the whole machine slept, could not work either, so the rest of the step does not count.
// - Both sides slept: one second counts, then the peer has the rest of its limit to answer.
// - The peer alone stood still: this side's steps stay short, so the limit runs on as by wall time.
// - A peer that is alive and silent is therefore always given up: after the limit in running time, at the latest after
//   limit / 1 s steps of any length.
// Only QueryPerformanceCounter is used. It runs on during sleep on Windows; the rule gives the same verdict on a system
// where it does not. QueryUnbiasedInterruptTime is not used: it leaves out a sleep, but not a suspended process.
// The one second is the value of ticket 0997's kFreezeGapMs (shell/composite/lk_hung.h) and ticket 5778's kStandstillMs
// (proxy/src/proxy_combat_hold.h). Single-threaded: the waiting thread owns its clock.
// Library-core rules (PROTOCOL.md section 11): C++11, no STL.
#pragma once
#include <stdint.h>

namespace vpipc {

struct RunClock {
    uint64_t prev = 0;         // the last clock read
    uint64_t counted = 0;      // running time since begin(), in ticks of the clock
    uint64_t left_out = 0;     // the parts of standstills that were not counted
    uint32_t standstills = 0;  // steps longer than one second

    void begin(uint64_t now) {
        prev = now;
        counted = left_out = 0;
        standstills = 0;
    }
    // Every pass of the waiting loop. freq: ticks per second, which is also the most one step counts. Returns the ticks
    // of this step that were not counted (0: an ordinary step).
    uint64_t step(uint64_t now, uint64_t freq) {
        const uint64_t d = now > prev ? now - prev : 0;
        prev = now;
        if (d <= freq) {
            counted += d;
            return 0;
        }
        counted += freq;
        left_out += d - freq;
        ++standstills;
        return d - freq;
    }
};

}  // namespace vpipc
