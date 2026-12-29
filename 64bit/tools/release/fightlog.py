"""The one reader of a fight the server lost, in a game's vpproxy.log (tickets 5795 and 5800).

Since ticket 5783 the first fight route S loses is let go with a LOUD line of proxy/src/proxy_route_s.cpp and no box; a
second loss within its rules disarms route S, with a box. Both leave a line in the vpproxy.log of the game's run folder
(<user>/Logs/VP64/run/<yyyymmdd-hhmmss>-<EXE pid>-<n>/). Standard library only and no import of this repository: the
release stages import it (stages/_common.py gives the same names), tools/harness/turns.py and tools/mp load it by path.

A loss a test makes on purpose is DECLARED, never switched off: C5_EXPECT_LOST_FIGHTS in the environment (or the
caller's own option) holds a count, `2`, or event ids, `id:31,id:55`. A count allows that many fights let go, an id allows
one loss of that event; any other is a fault, and so are a disarm, a missing log and a declaration that cannot be read.
"""
from __future__ import annotations

import os
import re
import time
from pathlib import Path

LET_GO_LINE, DISARMED_LINE = 'route S: ONE FIGHT LET GO', 'route S: DISARMED'
LET_GO_RE = re.compile(LET_GO_LINE + r": the hold's watchdog dropped fight event id (\d+) after \d+ ms \(([^)]*)\)")
EXPECT_ENV = 'C5_EXPECT_LOST_FIGHTS'
NOT_CHECKED = 'fights let go not checked'
RUN_RE = re.compile(r'(\d{8}-\d{6})-(\d+)-\d+')


def fight_lines(text: str) -> dict:
    """{'fights_let_go': ['event id N (its bound)', ...], 'disarmed': [line, ...]} of a vpproxy.log's text: one entry per
    line, a line whose words changed as it stands."""
    out = {'fights_let_go': [], 'disarmed': []}
    for ln in (text or '').splitlines():
        if LET_GO_LINE in ln:
            m = LET_GO_RE.search(ln)
            out['fights_let_go'].append(f'event id {m.group(1)} ({m.group(2)})' if m else ln.strip()[:300])
        elif DISARMED_LINE in ln:
            out['disarmed'].append(ln.strip()[:300])
    return out


def undeclared(lost: list, declared: str) -> list:
    """The fights of `lost` that `declared` does not cover. ValueError when it cannot be read."""
    d = declared.strip()
    if re.fullmatch(r'\d+', d):
        return list(lost) if len(lost) > int(d) else []
    ids = [x.strip() for x in d.split(',')]
    if not all(re.fullmatch(r'id:\d+', x) for x in ids):
        raise ValueError(declared)
    left = []
    for f in lost:
        m = re.match(r'event id (\d+) ', f)
        if m and f'id:{m.group(1)}' in ids:
            ids.remove(f'id:{m.group(1)}')
        else:
            left.append(f)
    return left


def fight_faults(lines: dict, declared: str | None = None) -> list:
    """What a gate says about fight_lines(): a fault for the fights let go (that `declared` does not cover), another for a
    disarm; [] when clean."""
    lost, dis, out, tail = lines.get('fights_let_go') or [], lines.get('disarmed') or [], [], ''
    if declared:
        tail = f' (declared: {declared})'
        try:
            lost = undeclared(lost, declared)
        except ValueError:
            out.append(f'the declared fights {declared!r} cannot be read (a count, or id:N,id:N)')
    return out + ([f'one fight let go x{len(lost)}: {", ".join(lost)}{tail}'] if lost else []) + (
        [f'route S DISARMED x{len(dis)}: {dis[0]}'] if dis else [])


def check_log(path, declared: str | None = None) -> tuple:
    """(facts, faults) of one vpproxy.log for a gate. No log is a fault: a gate that cannot look does not pass.
    declared: the caller's own, else C5_EXPECT_LOST_FIGHTS."""
    declared = declared or os.environ.get(EXPECT_ENV) or None
    facts = {'log': str(path) if path else None, **({'declared': declared} if declared else {})}
    try:
        text = Path(path).read_text(encoding='utf-8', errors='replace') if path else None
    except OSError:
        text = None
    if text is None:
        return facts, [f'no vpproxy.log{f" ({path})" if path else ""}: {NOT_CHECKED}']
    facts.update(fight_lines(text))
    return facts, fight_faults(facts, declared)


def stamp_time(name: str) -> float | None:
    """The local time in a run folder's name as epoch seconds, None for another name."""
    m = RUN_RE.fullmatch(name)
    try:
        return time.mktime(time.strptime(m.group(1), '%Y%m%d-%H%M%S')) if m else None
    except (ValueError, OverflowError):
        return None


def game_logs(user, pid, since: float | None = None) -> list:
    """The vpproxy.log of every run folder of game `pid` under <user>/Logs/VP64/run, oldest first; with `since` (the
    game's start, epoch seconds) without the folders of an earlier game that had the same pid."""
    out = []
    for p in sorted((Path(user) / 'Logs' / 'VP64' / 'run').glob(f'*-{pid}-*/vpproxy.log')):
        m, t = RUN_RE.fullmatch(p.parent.name), stamp_time(p.parent.name)
        if m and m.group(2) == str(pid) and t is not None and (since is None or t >= since - 2):
            out.append(p)
    return out
