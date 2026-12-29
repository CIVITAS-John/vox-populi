#!/usr/bin/env bash
# Ticket 5510 (one plain GAP on desk 0136): the callers of the shared non-fatal report tail. From the root of a checkout of the
# branch with everything committed, one step at a time (tools/queue/desk_turn.py runs them; runbook 6.1a):
#   bash proxy/tests/report_nonfatal/gap5510.sh STEP
#   dry        the checks, the planted faults' texts and the EXE address header from the copy they are built in, nothing heavy
#   route combat sound effect   the four callers' own suites, plain and ASan
#   nonfatal   test_report_nonfatal.py, plain and ASan
#   faults     planted faults in a copy of the sources: each must be found by the unit
#   proxy      the product build at deps/dll.lock's pin;  rt: test_proxy_rt.py on it beside a server build kept in $SRV
# Output in $OUT, "STEP <name> rc=<rc> <s>s" in $OUT/summary.txt; a step that passed at this commit leaves $OUT/done-<name>-<commit>
# and is not run again. No game, nothing installed, nothing outside $OUT is written. Own code (GPL-3.0-or-later).
set -u -o pipefail
W=C:/c5-64bit-work/5510; OUT=${OUT:-$W/gap}
SRC=C:/c5-64bit-work/lock-source/90095357a/src   # the kept source at deps/dll.lock's commit, read only
SRV=${SRV:-$W/srvbin}                            # bin/ of a server build with the same pin and the same wire files
N=${1:?a step}; H=$(git rev-parse HEAD); H9=${H:0:9}
[ -z "$(git status --porcelain --untracked-files=no)" ] || { echo "uncommitted changes"; exit 2; }
grep -q '^commit *= *90095357a' deps/dll.lock || { echo "deps/dll.lock has another pin"; exit 2; }
[ -d "$SRC" ] && [ -f "$SRV/VP64Server.exe" ] || { echo "no $SRC or no $SRV"; exit 2; }
free=$(python -I -c "import shutil;print(shutil.disk_usage('C:/').free//2**20)"); [ "$free" -ge 46080 ] || { echo "C: $free MB free"; exit 3; }
mkdir -p "$OUT"; MARK=$OUT/done-$N-$H9
[ ! -e "$MARK" ] || { echo "$N passed at $H9 already"; exit 0; }
export C5_QUIETLOCK_WHO=impl-5510 C5_JOB_OWNER=impl-5510 CMAKE_BUILD_PARALLEL_LEVEL=4 PYTHONDONTWRITEBYTECODE=1
unset VP64_OPTIONS VP_LUAEXEC VPPROXY_LOG_DIRECT VPPROXY_TEST_CONFIG_INI C5_DOCUMENTS
ql() { python -I perf/quietlock/quietlock.py run --who impl-5510 --what "5510 $N" -- "$@"; }
suite() { ql python -I -X utf8 "$1" --scratch "$OUT/t-$N-$H9"; }

T=$OUT/tree-$H9
copy() {
	[ -e "$T/.whole" ] || { mkdir -p "$T" && git archive "$H" proxy shell exebuild options ipc deps tools perf server/src render/src/shaders ':(exclude)**/evidence/**' | tar -x -C "$T" && touch "$T/.whole"; } || return 1
	git show "$H:proxy/src/proxy_report.cpp" > "$T/proxy/src/proxy_report.cpp"
}
# fault NAME OLD NEW FAIL-TEXT: OLD is in proxy_report.cpp once; with NEW the unit must fail by a check that holds FAIL-TEXT
fault() {
	copy && python -I - "$T/proxy/src/proxy_report.cpp" "$2" "$3" <<'PY' || return 1
import sys
p, old, new = sys.argv[1:]
b = open(p, 'rb').read()
assert b.count(old.encode()) == 1, (old, b.count(old.encode()))
open(p, 'wb').write(b.replace(old.encode(), new.encode()))
PY
	[ -z "${DRY:-}" ] || { echo "ok dry $1"; return 0; }
	local o=$OUT/fault-$1.out
	if ql python -I -X utf8 "$T/proxy/tests/report_nonfatal/test_report_nonfatal.py" --scratch "$OUT/t-fault-$1-$H9" --no-asan > "$o" 2>&1; then
		echo "FAIL fault $1: not found"; return 1; fi
	grep -qF -- "FAIL $4" "$o" || { echo "FAIL fault $1: failed without \"$4\""; tail -5 "$o"; return 1; }
	echo "ok fault $1: found ($(grep -c '^    FAIL' "$o") FAIL lines)"
}
faults() {
	local bad=0
	fault popup-without-a-box 'if (in.noBox)   // ticket 5510' 'if (false)   // ticket 5510' 'legacy route-s no box, started: no popup' || bad=1
	fault no-line 'if (sink.log && sink.noBoxLine)' 'if (false)' 'legacy route-s no box, started: the same log lines' || bad=1
	fault no-flush $'sink.log((prefix + sink.noBoxLine).c_str());\n\t\tif (sink.flush) sink.flush();' $'sink.log((prefix + sink.noBoxLine).c_str());' \
		'legacy route-s no box, started: the same order of lines, popup and flush' || bad=1
	copy || bad=1
	return $bad
}
rt() {
	local b=$OUT/srv-$H9
	[ -e "$b/.whole" ] || { mkdir -p "$b" && cp -r "$SRV" "$b/bin" && cp -r "$OUT/proxy-$H9" "$b/proxy" && cp -r "$OUT/proxy-$H9/gen" "$b/gen" && touch "$b/.whole"; } || return 1
	ql python -I -X utf8 proxy/tools/test_proxy_rt.py --build "$b" --scratch "$OUT/t-rt-$H9"
}
t0=$(date +%s)
( case $N in
	dry) DRY=1 faults && python -I "$T/tools/exebuild/emit_header.py" --out "$OUT/dry-gen" && for f in proxy/tests/{route_s/test_route_s,combat_hold/test_combat_hold,sound_exec/test_sound_exec,effect_player/test_effect_player,report_nonfatal/test_report_nonfatal}.py proxy/tools/test_proxy_rt.py proxy/build_proxy.py; do
		python -I -X utf8 $f --help > /dev/null || exit 1; done ;;
	route) suite proxy/tests/route_s/test_route_s.py ;;
	combat) suite proxy/tests/combat_hold/test_combat_hold.py ;;
	sound) suite proxy/tests/sound_exec/test_sound_exec.py ;;
	effect) suite proxy/tests/effect_player/test_effect_player.py ;;
	nonfatal) suite proxy/tests/report_nonfatal/test_report_nonfatal.py ;;
	faults) faults ;;
	proxy) ql python -I -X utf8 proxy/build_proxy.py --src "$SRC" --out "$OUT/proxy-$H9" --jobs 4 ;;
	rt) rt ;;
	*) echo "unknown step $N"; exit 2 ;;
esac ) > "$OUT/$N.log" 2>&1
rc=$?
echo "STEP $N $H9 rc=$rc $(( $(date +%s) - t0 ))s $(grep -E 'passed|OK in|FAILED|ok fault' "$OUT/$N.log" | tail -1 | cut -c1-160)" | tee -a "$OUT/summary.txt"
[ $rc = 0 ] && [ "$N" != dry ] && touch "$MARK"
[ $rc = 0 ] || grep -m 20 -E 'FAIL|rror' "$OUT/$N.log"
exit $rc
