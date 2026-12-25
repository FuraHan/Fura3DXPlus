#!/bin/bash
# modes.sh PROFILE OUTDIR MODE...: each mode played by script in a headless browser, all at once (JOBS=1: one at a time, for speeds), a line each. PROFILE: one with the data
# imported (test.mjs --import). The modes: experimental/common/modes.sh's, Full's menus. X='&NAME=value': more variables. The save is a copy of output/save.
cd "$(dirname "$0")"; P=$1; O=$2; shift 2; mkdir -p "$O"
one() {
  n=$1; D="MT3DX_AUTODRIVE=1&MT3DX_AUTOPILOT=1"; G="3:@OK;1:@OK;"; R="10:@RIGHT;"; W=55 S=20,30,40,50
  case $n in
    ta)       q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}$R$R${R}10:@OK;12:@OK;0:@OK%2B&$D";;
    finish)   q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}$R$R${R}10:@OK;12:@OK;0:@OK%2B&WMMT_TA_GOAL=900&$D" W=80 S=40,55,65,75;;
    fast)     q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}$R$R${R}10:@OK;12:@OK;0:@OK%2B&MT3DX_AUTODRIVE=1&WMMT_PILOT=1" W=75 S=30,45,60,70;;
    story)    q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}0:@OK%2B&MT3DX_STORY_KM=1&MT3DX_STORY_WIN=1&$D" W=80 S=30,45,60,75;;
    ghost)    q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}${R}0:@OK%2B&$D";;
    ten)      q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}$R${R}0:@OK%2B&$D";;
    free)     q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}10:@DOWN;10:@OK;0:@OK%2B&$D";;
    openroam) q="MT3DX_GOTO=10&MT3DX_SCRIPT=${G}10:@UP;10:@OK;0:@OK%2B&$D";;
    npc)      q="MT3DX_SCRIPT=${G}&MT3DX_LOCAL_TEST=2:npc_race&$D";;
    local*)   q="MT3DX_SCRIPT=${G}&MT3DX_LOCAL_TEST=${n#local}:race&MT3DX_LOCAL_AUTOGAS=1";;
    replay)   q="MT3DX_SCRIPT=${G}&MT3DX_GOTO=60&MT3DX_FR_MAP=0&$D&MT3DX_REPLAY=600:4:2&MT3DX_REPLAY_LEAVE=600";;
    freecam)  q="MT3DX_SCRIPT=${G}&MT3DX_GOTO=60&MT3DX_FR_MAP=0&$D&MT3DX_FREECAM=400:1:1";;
    *) echo "no mode $n"; return;;
  esac
  rm -rf "build/run-$n"; cp -r --reflink=auto "$P" "build/run-$n"
  node test.mjs --port=$(cat "$P/port") --profile="build/run-$n" --save=../../output/save --q="WEB_STATS=1&$q$X" --for=${T:-$W} --shots=$S --out="$O/$n" > "$O/$n.txt" 2>&1; e=$?
  rm -rf "build/run-$n"; l=$O/$n/log.txt
  echo "$n: exit $e | bad $(grep -ciE 'rc: |EXCEPTION|abort|failed|INVALID_|error' "$l") | race frame, cpu ms: $(grep -E 'screen -1 ' "$l" | sed -E 's/.*frame ([0-9.]+) ms \(worst ([0-9.]+), late ([0-9]+) of.*cpu ([0-9.]+) ms.*/\1(\2,\3)\/\4/' | tr '\n' ' ')| $(grep -oE 'memory [0-9]+' "$l" | tail -1) MB"
}
python3 serve.py --port $(cat "$P/port") > /dev/null & SERVE=$!; trap "kill $SERVE" EXIT; sleep 0.5
if [ "${JOBS:-3}" = 1 ]; then for m in "$@"; do one "$m"; done; else for m in "$@"; do one "$m" & while [ $(jobs -r | wc -l) -gt ${JOBS:-3} ]; do wait -n; done; done; while [ $(jobs -r | wc -l) -gt 1 ]; do wait -n; done; fi
