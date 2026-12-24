#!/bin/bash
# sweep.sh psp|pc OUT LANES COURSE:AREA:METRES[,METRES...]...: the time attack started at each place, one picture from behind and one from the roof:
# OUT/COURSE-METRES-0-psp.png, -1-psp.png DAY=: at night (or -pc: the PC's Lite build on the same data, one run a place). COURSE: steps to the right in the course select
E=$(cd "$(dirname "$0")/.." && pwd); W=$1; O=$2; N=$3; shift 3; mkdir -p "$O"; L=$(mktemp)
for p in "$@"; do if [ $W = pc ]; then for m in $(echo ${p##*:} | tr , ' '); do echo ${p%:*}:$m; done; else echo $p; fi; done > "$L"
one() { # places, lane
  IFS=: read c a m <<< "$1"; r=; for ((i = 0; i < c; i++)); do r+="12:@RIGHT;"; done
  V=("MT3DX_SCRIPT=3:@OK;1:@OK;37:@OK;26:@OK;28:@OK;37:@OK;10:@OK;${r}12:@OK;${DAY-13:@LEFT;}0:@OK+" MT3DX_TA_START=$a,${m%%,*}000 MT3DX_AUTODRIVE=1 MT3DX_AUTOPILOT=1)
  if [ $W = pc ]; then
    "$E/common/linux.sh" "$E/../output/mini/data" "$O/pc$2" 60 "${V[@]}" MT3DX_CAMTOGGLE=300 MT3DX_SHOT=$((c + 24)),$((c + 29)) MT3DX_AUTOQUIT=$((c + 30))
    i=0; for f in "$O"/pc$2/shot_*.png; do cp "$f" "$O/$c-$m-$((i++))-pc.png"; done
  else
    JOB=$2 "$E/common/run.sh" psp 115 "${V[@]}" MT3DX_SHOT=999 SWEEP=$a,$m > /dev/null 2>&1
    for f in "$E"/psp/build/out$2/at_*.png; do b=$(basename "$f" .png); cp "$f" "$O/$c-${b#at_}-psp.png"; done; cp "$E/psp/build/out$2/log.txt" "$O/$c-${m%%,*}.log"
  fi
}
for ((l = 1; l <= N; l++)); do (awk "NR % $N == $l % $N" "$L" | while read p; do one $p s$l < /dev/null; done) & done; wait; rm "$L"; ls "$O" | grep -c -- "-$W.png"
