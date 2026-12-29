#!/usr/bin/env bash
# 5734 GAP (one plain GAP on desk 0136, 4 min with 5735's step on 2026-12-18, the purity test not cached; the minutes below are the estimates from before):
# the proxy's build and the offline tests of the in-game options menu's table. Run it from the root of a checkout of
# lead1-5669, only inside a desk place:
#   W=C:/c5-64bit-work/5734 bash proxy/tests/vp64_menu/gap_5734.sh [STEP ...]      (no step: all, in the order of ALL)
#   menu        proxy/tests/vp64_menu plain, list comparison, negative run, ASan                          about 2 min
#   ui          5735: proxy/tests/vp64_menu_ui, the screen in a Lua built from source; option table     about 1 min
#   livereload  proxy/tests/livereload plain and ASan (the frame hook's new chain)                         about 1 min
#   boot        proxy/tests/options_boot unchanged, plain and ASan (proxy_options.cpp built without the menu) about 2 min
#   proxy       build_proxy.py at deps/dll.lock's pin, with the purity test (1 min cached, 4 to 6 min not)  about 6 min
#   linked      the built DLL carries the menu (its file name and its log lines)                            seconds
# Each step logs "STEP <name> rc=<rc> <s>s" into $W/gap/gap.log, its output into $W/gap/<name>.log. Exit code: 0 when every
# step passed, else 1. Nothing is installed, no game is started, every options file is under $W (the tests refuse others).
set -u -o pipefail
W=${W:-C:/c5-64bit-work/5734}
SRC=${SRC:-C:/c5-64bit-work/5734/src-e90b3913f}   # a source copy at deps/dll.lock's commit, read only
WT=$(pwd)
G=$W/gap
[ -f "$WT/proxy/src/proxy_vp64_menu.cpp" ] || { echo "run it from the root of the branch's checkout"; exit 2; }
mkdir -p "$G" || exit 2
export C5_JOB_OWNER=impl-5734 C5_POOL_OWNER=impl-5734 C5_QUIETLOCK_WHO=impl-5734 PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
QL="python -I perf/quietlock/quietlock.py run --who impl-5734 --what"

step() {
	local name="$1"; shift
	local t0; t0=$(date +%s)
	"$@" > "$G/$name.log" 2>&1
	local rc=$?
	echo "STEP $name rc=$rc $(( $(date +%s) - t0 ))s" | tee -a "$G/gap.log"
	[ "$rc" = 0 ] || grep -m 20 -E '^FAIL|error' "$G/$name.log"
	return $rc
}

s_menu() { $QL "5734 vp64_menu tests" -- python -I -X utf8 proxy/tests/vp64_menu/test_vp64_menu.py --scratch "$W/t-menu"; }
s_ui() { $QL "5735 vp64_menu_ui tests" -- python -I -X utf8 proxy/tests/vp64_menu_ui/test_vp64_menu_ui.py --scratch "$W/t-ui"; }
s_livereload() { $QL "5734 livereload tests" -- python -I -X utf8 proxy/tests/livereload/test_livereload.py --scratch "$W/t-livereload"; }
s_boot() { $QL "5734 options_boot tests" -- python -I -X utf8 proxy/tests/options_boot/test_options_boot.py --scratch "$W/t-boot"; }
s_proxy() { $QL "5734 proxy build" -- python -I -X utf8 proxy/build_proxy.py --src "$SRC" --out "$W/proxy"; }
s_linked() {
	local dll="$W/proxy/bin/CvGameCore_Expansion2.dll" text
	[ "$dll" -nt "$WT/proxy/src/proxy_vp64_menu.cpp" ] || { echo "FAIL $dll is missing or older than the source"; return 1; }
	for text in 'VP64OptionsMenu' 'VP64MenuOpened' 'VP64MenuAttach' 'LoadNewContext(%s)%s'; do
		grep -aqF -- "$text" "$dll" || { echo "FAIL the built DLL does not hold \"$text\""; return 1; }
	done
	echo "ok the built DLL holds the menu's strings"
}

ALL="menu ui livereload boot proxy linked"
STEPS="${*:-$ALL}"
fails=0
echo "GAP 5734 $(date '+%Y-%m-%d %H:%M:%S') $(git rev-parse --short HEAD) steps: $STEPS" | tee -a "$G/gap.log"
for s in $STEPS; do
	case " $ALL " in *" $s "*) ;; *) echo "unknown step $s"; exit 2;; esac
	step "$s" "s_$s" || fails=$((fails + 1))
done
echo "GAP 5734 done: $fails step(s) failed" | tee -a "$G/gap.log"
[ "$fails" = 0 ]
