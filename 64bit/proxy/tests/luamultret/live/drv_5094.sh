#!/bin/bash
# Ticket 5094 (fork PR #28): the live check of proxy_luamultret.h. A release installer laid on a claimed VP 5.5 test
# instance (EXE 26577625, EnableLuaDebugLibrary = 1), then only the x86 proxy swapped for one built with the change
# (the composite's manifest rewritten as drv_0860.sh swap does; every original kept with its SHA-256 and put back by
# hash), and new games on a stock map script that does not wrap: the feed's snapshot names the grid that reached the DLL.
# Everything else is server/evidence/5093/drv_5093.sh (install, remove, stamp, new, watch, grid, turns, stop, collect).
# Run from the worktree root with the instance's claim. Written 2026-12-01 for this repository (GPL-3.0-or-later).
# Usage: drv_5094.sh INSTANCE PHASE [ARGS]
#   swapproxy PROXYBIN | swapproxy back   the x86 proxy of a build_proxy.py --out bin into the layout / the original back
#   lualine                               the Lua.log lines of the map script's grid and the Runtime Error lines
#   (any other phase)                     drv_5093.sh
set -u -o pipefail
I=${1:?instance}; PH=${2:?phase}; shift 2
export W5093=${W5094:-C:/c5-64bit-work/5094/run}
export EXE5093=${EXE5094:-"$USERPROFILE/Desktop/c5-64bit-patch-deliverables/0.1b6h1/VP64-Patch-0.1b6h1-for-VP5.5.exe"}
export C5_OWNER5093=${C5_OWNER5094:-impl-5094}
export ROOT5093=${ROOT5094:-F:/c5-instances}
OWNER=$C5_OWNER5093
export C5_POOL_OWNER=$OWNER C5_JOB_OWNER=$OWNER C5_QUIETLOCK_WHO=$OWNER
MG="$ROOT5093/$I/Documents/My Games/Sid Meier's Civilization 5"
GAME="$ROOT5093/$I/install"
CP="$MG/MODS/(1) Community Patch"
if [ -d "$GAME/Assets/DLC/VP_MODPACK/Mods/(1) Community Patch" ] && [ ! -f "$CP/CvGameCore_Expansion2.dll" ]; then
  CP="$GAME/Assets/DLC/VP_MODPACK/Mods/(1) Community Patch"; fi
EV=$W5093/inst-$I; mkdir -p "$EV"
sha() { sha256sum "$1" | cut -d' ' -f1 | tr -d '*'; }
running() { python -I tools/harness/cli.py -i "$I" status --json 2>/dev/null | grep -q '"running": true'; }
echo "== $(date '+%F %T') $I $PH $*"
case "$PH" in
swapproxy)
  PB=${1:?proxy bin or back}
  running && { echo "refused: the game runs"; exit 4; }
  if [ "$PB" = back ]; then
    rc=0
    for f in CvGameCore_Expansion2.dll shell_composite.sha256; do
      [ -f "$EV/$f.installed" ] || { echo "nothing to put back for $f"; rc=4; continue; }
      cp -p "$EV/$f.installed" "$CP/$f"
      [ "$(sha "$CP/$f")" = "$(cat "$EV/$f.installed.sha")" ] && echo "$f back by hash $(cut -c1-16 "$EV/$f.installed.sha")" \
        || { echo "HASH MISMATCH $f"; rc=5; }
    done
    python -I proxy/tools/shell_manifest.py check "$CP" | tail -1
    exit $rc
  fi
  [ -f "$PB/CvGameCore_Expansion2.dll" ] || { echo "no proxy in $PB"; exit 2; }
  for f in CvGameCore_Expansion2.dll shell_composite.sha256; do
    if [ ! -f "$EV/$f.installed" ]; then cp -p "$CP/$f" "$EV/$f.installed"; sha "$CP/$f" > "$EV/$f.installed.sha"; fi
    [ "$(sha "$EV/$f.installed")" = "$(cat "$EV/$f.installed.sha")" ] || { echo "backup mismatch $f"; exit 5; }
  done
  cp "$PB/CvGameCore_Expansion2.dll" "$CP/CvGameCore_Expansion2.dll"
  python -I proxy/tools/shell_manifest.py write --proxy "$CP/CvGameCore_Expansion2.dll" --composite "$CP/shell_composite.dll" | tail -1
  python -I proxy/tools/shell_manifest.py check "$CP" | tail -1 || exit 5
  echo "swapped: proxy $(sha "$CP/CvGameCore_Expansion2.dll" | cut -c1-16) (installed $(cut -c1-16 "$EV/CvGameCore_Expansion2.dll.installed.sha"))" ;;
lualine)
  grep -a -n -i -E "Runtime Error|GetMapInitData|Width|WrapX" "$MG/Logs/Lua.log" | tail -${1:-20} ;;
*)
  bash server/evidence/5093/drv_5093.sh "$I" "$PH" "$@" ;;
esac
