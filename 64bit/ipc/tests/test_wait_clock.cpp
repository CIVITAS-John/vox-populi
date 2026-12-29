// tests/test_wait_clock.cpp - the limit of a wait counts running time, not wall time (ticket 5789; run_clock.h).
// Single process, no real time: src/wait.cpp is compiled into this file with a stand-in clock and a stand-in kernel
// wait, so ten minutes and an hour of sleep pass in an instant and the product needs no seam. The linker takes the
// functions of wait.cpp from here (the library's wait.obj is never pulled in). The same file compiles against the
// wait.cpp before 5789: that is the failing-first run. Real suspended processes: test_lifecycle, suspended_*.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "check.h"
#include "endpoint_impl.h"
#include "internal.h"
#include "wait_fast.h"

namespace fake {

const uint64_t kFreq = 10000000;  // ticks per second, as on Windows 10 and 11
const uint64_t kMs = kFreq / 1000;

uint64_t now = 0;
uint32_t reads = 0;           // clock reads
uint32_t waits = 0;           // kernel waits
uint32_t lastAskedMs = 0;     // the timeout of the last kernel wait
uint32_t jumpAtRead = 0;      // at this clock read (1-based) the machine has slept jumpMs (a sleep inside the spin)
uint64_t jumpMs = 0;
// what one kernel wait does: n is its number (1-based); it moves the clock itself and returns the wait's result
DWORD (*script)(uint32_t n, DWORD ms) = nullptr;

void reset(DWORD (*s)(uint32_t, DWORD)) {
    now = 1234567;
    reads = waits = lastAskedMs = jumpAtRead = 0;
    jumpMs = 0;
    script = s;
}
BOOL WINAPI Counter(LARGE_INTEGER* li) {
    ++reads;
    now += 3;  // 0.3 us per read: a spin ends
    if (reads == jumpAtRead) now += jumpMs * kMs;
    li->QuadPart = (LONGLONG)now;
    return TRUE;
}
BOOL WINAPI Frequency(LARGE_INTEGER* li) {
    li->QuadPart = (LONGLONG)kFreq;
    return TRUE;
}
DWORD WINAPI Wait(DWORD, const HANDLE*, BOOL, DWORD ms) {
    lastAskedMs = ms;
    return script(++waits, ms);
}

}  // namespace fake

#define QueryPerformanceCounter fake::Counter
#define QueryPerformanceFrequency fake::Frequency
#define WaitForMultipleObjects fake::Wait
#include "../src/wait.cpp"
#undef QueryPerformanceCounter
#undef QueryPerformanceFrequency
#undef WaitForMultipleObjects

using namespace vpipc;

namespace {

const uint32_t kLimitMs = 600000;  // the client's default (WaitConfig::clientCallTimeoutMs; test_lifecycle checks it)
const uint64_t kHourMs = 3600000;

volatile uint32_t g_word = 0;
volatile uint32_t g_mySleeping = 0, g_peerSleeping = 0;
int g_warns = 0, g_errors = 0;
char g_lastError[400];
char g_lastWarn[400];

void on_log(void*, LogLevel level, const char* text) {
    if (level == LogLevel::Warn) {
        ++g_warns;
        _snprintf(g_lastWarn, sizeof(g_lastWarn) - 1, "%s", text);
    }
    if (level == LogLevel::Error) {
        ++g_errors;
        _snprintf(g_lastError, sizeof(g_lastError) - 1, "%s", text);
    }
}

struct Out {
    WaitResult r;
    double wallMs;
    uint32_t waits, reads;
};

// One wait for the peer's answer as a client's call makes it: no explicit timeout, the limit from the WaitConfig.
// limitMs 0: no limit, which only the server's side has (a client's 0 becomes clientCallTimeoutMs, bug 0113).
Out reply_wait(DWORD (*script)(uint32_t, DWORD), uint32_t limitMs = kLimitMs, uint32_t jumpAtRead = 0,
               uint64_t jumpMs = 0, uint32_t spinUs = 100, uint32_t timeoutMs = INFINITE) {
    WaitConfig wc;
    wc.callTimeoutMs = limitMs;
    EndpointImpl* ep = EndpointImpl::create_detached_for_test(limitMs ? Side::Client : Side::Server, GetCurrentProcess(), wc);
    ep->cfg_.onLog = &on_log;
    WaitEnv env;
    env.mySleeping = &g_mySleeping;
    env.peerSleeping = &g_peerSleeping;
    env.ep = ep;
    g_word = 0;
    g_warns = g_errors = 0;
    g_lastError[0] = g_lastWarn[0] = 0;
    fake::reset(script);
    fake::jumpAtRead = jumpAtRead;
    fake::jumpMs = jumpMs;
    const uint64_t t0 = fake::now;
    const volatile uint32_t* words[1] = {&g_word};
    const uint32_t seen = 0;
    Out o;
    o.r = wait_change(env, words, &seen, 1, spinUs, timeoutMs, nullptr);
    o.wallMs = (double)(fake::now - t0) / (double)fake::kMs;
    o.waits = fake::waits;
    o.reads = fake::reads;
    ep->peerProcess_ = nullptr;
    EndpointImpl::destroy(ep);
    CHECK_EQ(g_mySleeping, 0u);
    return o;
}

const char* name_of(WaitResult r) {
    switch (r) {
    case WaitResult::Changed: return "Changed";
    case WaitResult::PeerDied: return "PeerDied";
    case WaitResult::PeerClosed: return "PeerClosed";
    case WaitResult::PeerHung: return "PeerHung";
    case WaitResult::Timeout: return "Timeout";
    }
    return "?";
}
void show(const char* what, const Out& o) {
    printf("  %s: %s after %.0f ms by the clock, %u kernel waits, %u clock reads\n", what, name_of(o.r), o.wallMs, o.waits,
           o.reads);
}

DWORD pass(DWORD ms) {
    fake::now += ms * fake::kMs;
    return WAIT_TIMEOUT;
}
DWORD sleep_machine(uint64_t ms) {
    fake::now += ms * fake::kMs;
    return WAIT_TIMEOUT;
}

// ---- the scripts ----
DWORD sleeps_then_answers(uint32_t n, DWORD ms) {  // asleep for an hour in the 10th step; the answer 2 s after waking
    if (n == 10) return sleep_machine(kHourMs);
    if (n == 30) {
        g_word = 1;
        return WAIT_OBJECT_0;
    }
    return pass(ms);
}
DWORD never_answers(uint32_t, DWORD ms) { return pass(ms); }
DWORD sleeps_and_never_answers(uint32_t n, DWORD ms) { return n == 3000 ? sleep_machine(kHourMs) : pass(ms); }
DWORD always_stands(uint32_t, DWORD) { return sleep_machine(5000); }
DWORD step_of_one_second(uint32_t, DWORD) { return sleep_machine(999); }
DWORD sleeps_and_peer_dead(uint32_t n, DWORD ms) {
    if (n < 10) return pass(ms);
    sleep_machine(kHourMs);
    return WAIT_OBJECT_0 + 1;
}
DWORD sleeps_then_peer_dies(uint32_t n, DWORD ms) {
    if (n == 10) return sleep_machine(kHourMs);
    if (n == 12) return WAIT_OBJECT_0 + 1;
    return pass(ms);
}
DWORD answered_while_asleep(uint32_t n, DWORD ms) {
    if (n < 10) return pass(ms);
    g_word = 1;
    return sleep_machine(kHourMs);
}
DWORD answers_second_wait(uint32_t n, DWORD ms) {
    if (n == 2) {
        g_word = 1;
        return WAIT_OBJECT_0;
    }
    return pass(ms);
}

}  // namespace

TEST(sleep_inside_a_call_does_not_end_it) {
    const Out o = reply_wait(&sleeps_then_answers);
    show("asleep for 1 h, the answer 2 s after waking", o);
    CHECK(o.r == WaitResult::Changed);
    CHECK_EQ(o.waits, 30u);
    CHECK_EQ(g_errors, 0);
    CHECK_EQ(g_warns, 1);  // the standstill has its line
    CHECK(strstr(g_lastWarn, "STANDSTILL: this process stood still for 3600000 ms") != nullptr);
}

TEST(sleep_inside_the_spin_does_not_end_it) {
    const Out o = reply_wait(&answers_second_wait, kLimitMs, 3, kHourMs);
    show("asleep for 1 h in the spin, the answer in the second step", o);
    CHECK(o.r == WaitResult::Changed);
    CHECK_EQ(o.waits, 2u);
}

TEST(answer_that_came_during_the_sleep) {
    const Out o = reply_wait(&answered_while_asleep);
    show("answered while this side was asleep", o);
    CHECK(o.r == WaitResult::Changed);
    CHECK_EQ(g_warns + g_errors, 0);
}

TEST(living_peer_that_never_answers_times_out) {
    const Out o = reply_wait(&never_answers);
    show("alive, never answers, no sleep", o);
    CHECK(o.r == WaitResult::Timeout);
    CHECK(o.wallMs >= 600000.0 && o.wallMs < 600200.0);
    CHECK_EQ(g_warns, 0);
}

TEST(living_peer_that_never_answers_times_out_after_a_sleep) {
    const Out o = reply_wait(&sleeps_and_never_answers);
    show("alive, never answers, asleep for 1 h after 5 min", o);
    CHECK(o.r == WaitResult::Timeout);
    // 600 s in which this side ran, one of them for the sleep
    CHECK(o.wallMs >= 600000.0 + kHourMs - 1000.0 && o.wallMs < 600200.0 + kHourMs);
    CHECK_EQ(g_errors, 1);
    CHECK(strstr(g_lastError, "limit 600000 ms") != nullptr && strstr(g_lastError, "1 STANDSTILL steps") != nullptr);
}

TEST(never_taken_for_healthy_for_ever) {
    // Every step stands still: one second each, so the wait still ends after 600 steps.
    const Out o = reply_wait(&always_stands);
    show("every step stands still for 5 s", o);
    CHECK(o.r == WaitResult::Timeout);
    CHECK(o.waits >= 600u && o.waits <= 601u);
    CHECK(g_warns >= 1 && g_warns <= 5);  // the lines are bounded
}

TEST(slow_steps_up_to_one_second_count_in_full) {
    const Out o = reply_wait(&step_of_one_second);
    show("every step 999 ms", o);
    CHECK(o.r == WaitResult::Timeout);
    CHECK(o.wallMs >= 600000.0 && o.wallMs < 601100.0);
    CHECK_EQ(g_warns, 0);
}

TEST(dead_peer_is_noticed_at_once) {
    Out o = reply_wait(&sleeps_and_peer_dead);
    show("the peer is dead at waking", o);
    CHECK(o.r == WaitResult::PeerDied);
    CHECK_EQ(o.waits, 10u);
    o = reply_wait(&sleeps_then_peer_dies);
    show("the peer dies 100 ms after waking", o);
    CHECK(o.r == WaitResult::PeerDied);
    CHECK_EQ(o.waits, 12u);
}

TEST(explicit_timeout_and_no_limit) {
    // An explicit timeout (serve() in its chunks) keeps its length; its standstills are not logged.
    Out o = reply_wait(&never_answers, kLimitMs, 0, 0, 100, 250);
    show("explicit 250 ms", o);
    CHECK(o.r == WaitResult::Timeout);
    CHECK(o.wallMs >= 250.0 && o.wallMs < 252.0);
    CHECK_EQ(o.waits, 3u);
    CHECK_EQ(g_warns + g_errors, 0);
    // No limit (the server's side): an hour's sleep ends nothing and has no line.
    o = reply_wait(&sleeps_then_answers, 0);
    show("no limit", o);
    CHECK(o.r == WaitResult::Changed);
    CHECK_EQ(g_warns + g_errors, 0);
}

TEST(cost_of_a_wait) {
    // An answer that is there at the first look reads no clock; a blocked step reads it once, as before 5789.
    fake::reset(&never_answers);
    g_word = 7;
    WaitEnv env;
    env.mySleeping = &g_mySleeping;
    env.peerSleeping = &g_peerSleeping;
    const volatile uint32_t* words[1] = {&g_word};
    const uint32_t seen = 0;
    CHECK(wait_change(env, words, &seen, 1, 100, INFINITE, nullptr) == WaitResult::Changed);
    CHECK_EQ(fake::reads, 0u);
    CHECK_EQ(fake::waits, 0u);
    const Out o = reply_wait(&answers_second_wait, kLimitMs, 0, 0, 0);
    show("no spin, the answer in the second step", o);
    CHECK_EQ(o.reads, 3u);  // the start and one per step
}

VPIPC_TEST_MAIN()
