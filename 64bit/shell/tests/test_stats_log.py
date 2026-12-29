"""Ticket 5961: when the composite writes its interval lines (`stats`, `unitfilter`, `modelfilter`, `lockstep 1s`, `pacing
1s`), key stats_log_ms: a player's 60 s, written early when something went wrong, and nothing lost in between.

lockstep_server.exe and test_host.exe on the hidden desktop (rule 14). The tests' own default is stats_log_ms=0 (every
stats_ms, shellrun.launch); here the environment gives the shipped value ("" = the default) or a short period. What counts
as trouble and the bound of the early writes: lk_quiet_test.cpp, Intervals(). Own code, 2026-12-22 (GPL-3.0-or-later).
"""
import time

import pytest

import shellrun
from test_lockstep import HOOK_COMMIT_WAIT_S, HOST, INI_EXACT, SERVER_S, lrun  # noqa: F401 (lrun: the fixture)
from test_pacing import lines_of, qpc

TICK_MS = 200
LONG_FRAME_MS = 100.0   # log_lines.h kLongFrameMs


def play(lrun, period, stall_s, seconds=6, server=(), host=(), **ini):
    """`period`: VPSHELL_STATS_LOG_MS ("" = the shipped 60 s). The server's stall is a long frame of the host (lockstep exact)."""
    lrun.set_ini(**dict(INI_EXACT, stats_ms=str(TICK_MS), pacing="1", **ini))
    go = lrun.dir / "stall.go"
    lrun.start_lockstep_server("--stall-on", str(go), "--stall-for", str(stall_s), *server, seconds=SERVER_S)
    lrun.start_host(*HOST, "--fake-cam-pan", "400", *host, seconds=seconds, env={"VPSHELL_STATS_LOG_MS": period})
    lrun.wait_log(r"lsprobe: hook ENABLED", timeout_s=HOOK_COMMIT_WAIT_S)
    time.sleep(2.0)
    go.write_text("go")


def sums(lines):
    secs, tot = lines_of(lines, "pacing 1s: "), lines_of(lines, "pacing totals: ")[-1]
    got = {k: sum(s[k] for s in secs) for k in ("presents", "wu", "freezes", "freezes50")}
    want = {"presents": tot["presents"], "wu": tot["world_updates"], "freezes": tot["freezes"], "freezes50": tot["freezes50"]}
    return got, want, secs, tot


@pytest.mark.parametrize("period", ["", "1500"])
def test_the_intervals_add_up_to_the_run(lrun, period):
    """Whatever mix of regular, early and last lines a run has, their sums are the run's own totals (counted apart from the
    intervals), their maxima the run's maxima, and their lengths the time between them."""
    play(lrun, period, 0.5)
    lines = lrun.finish()
    got, want, secs, tot = sums(lines)
    assert got == want and want["presents"] > 100, (got, want)
    assert abs(sum(s["freeze_ms"] for s in secs) - tot["freeze_ms"]) < 0.1 * len(secs) + 0.1
    assert abs(max(s["ft_max"] for s in secs) - tot["ft_max"]) < 0.02
    stats = lines_of(lines, " stats ")
    assert sum(s["frames"] for s in stats) == want["presents"], (len(stats), want)
    uf, uft = lines_of(lines, "unitfilter 1s: "), lines_of(lines, "unitfilter totals: ")
    assert len(uf) == len(uft) == len(stats) and sum(s["presents"] for s in uf) == uft[-1]["presents"] > 100
    # one line of each kind per interval, for the same reason; the last one is the process's end
    assert [s["log"] for s in stats] == [s["log"] for s in secs] and secs[-1]["log"] == "end", [s["log"] for s in secs]
    assert len(secs) >= 2 and (period == "" or any(s["log"] == "period" for s in secs)), [s["log"] for s in secs]
    span = (secs[-1]["qpc_end"] - secs[0]["qpc_end"]) * 1000.0 / qpc()[1]
    assert abs(sum(s["el_ms"] for s in secs[1:]) - span) < 1.0 * len(secs), (span, [s["el_ms"] for s in secs])


def test_every_tick_adds_up_too(lrun):
    """stats_log_ms=0 (the tools and these tests): a line at every tick as before 5961; the same sums but for the last,
    unfinished tick, which was never written."""
    play(lrun, "0", 0.5)
    got, want, secs, _ = sums(lrun.finish())
    assert len(secs) >= 15 and {s["log"] for s in secs} == {"period"}, [s["log"] for s in secs]
    most = max(s["presents"] for s in secs)
    assert 0 <= want["presents"] - got["presents"] <= 3 * most, (got, want, most)


def test_a_player_gets_few_lines_and_the_long_frame(lrun):
    """The shipped period: no line without a reason, and the server's 0.5-s stall is written at the tick after it, not at the
    end (the host lives on for seconds after it)."""
    play(lrun, "", 0.5, seconds=8)
    secs = lines_of(lrun.finish(), "pacing 1s: ")
    ticks = sum(s["el_ms"] for s in secs) / TICK_MS
    assert ticks > 30 and len(secs) < ticks / 2, (ticks, len(secs))
    for s in secs:
        assert s["log"] not in ("period", "full") and s["early_refused"] == 0, s
        assert s["log"] != "frame" or s["ft_max"] >= LONG_FRAME_MS - 0.01, s
    assert any(s["ft_max"] >= 400 and s["log"] not in ("end", "reset") for s in secs), secs


def test_a_fatal_end_keeps_the_open_interval(lrun):
    """A hung server ended by the proxy's route (test_host --fatal-sink: TerminateProcess, no DLL_PROCESS_DETACH): the
    interval is written before the proxy is asked (log=hung), what was counted after it at the end (log=end), and the sums
    are still the run's."""
    play(lrun, "", 6.0, seconds=14, server=("--stall-heartbeat-stop",), host=("--fatal-sink",), lockstep_hung_ms="3000")
    code = lrun.host.wait(40)
    assert code == 3, (code, shellrun.tail(lrun.host_log, 10), shellrun.tail(lrun.composite_log, 12))
    lines = lrun.log_lines()
    at = [i for i, ln in enumerate(lines) if "pacing: the process ends (why=fatal)" in ln]
    hung = [i for i, ln in enumerate(lines) if " stats " in ln and " log=hung " in ln]
    assert len(at) == 1 and len(hung) == 1 and hung[0] < at[0], (at, hung)
    assert " hung_ends=1 " in next(ln for ln in lines[hung[0]:] if "lockstep 1s:" in ln)
    got, want, secs, _ = sums(lines)
    assert got == want and want["presents"] > 100, (got, want, [s["log"] for s in secs])
