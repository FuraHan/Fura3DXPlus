#!/bin/bash
# versus.sh PROFILE URL OUTDIR PLAYERS: a race over the LAN screen between that many headless browsers on a running host (serve.py), 1 the host. PROFILE: one with the data of
# that URL (test.mjs --url=URL --import=host). JOINQ='&NAME=value': more variables for the joiners; HOSTFOR=, JOINFOR=: seconds each stays (90), LASTFOR= the last joiner; JOINURL=, JOINPROFILE=: the joiners' own.
cd "$(dirname "$0")"; T=$(basename "$3")-; P=$1; U=$2; O=$3; N=$4; mkdir -p "$O"
Q="WEB_STATS=1&MT3DX_NETLOG=1&MT3DX_KMLOG=1&MT3DX_AUDIO=1&MT3DX_VSKM=${KM:-1}&MT3DX_VSAREA=1&MT3DX_AUTODRIVE=1&MT3DX_AUTOPILOT=1&MT3DX_GOTO=36&MT3DX_SCRIPT=3:@OK;1:@OK;38:@OK%2B;13:@OK%2B;9:@OK%2B"
for i in $(seq 1 "$N"); do
  p=$P u=$U q="&MT3DX_VSAUTO=host:$N" f=${HOSTFOR:-90}
  [ "$i" -gt 1 ] && p=${JOINPROFILE:-$P} u=${JOINURL:-$U} q="&MT3DX_VSAUTO=join$JOINQ" f=${JOINFOR:-90}
  [ "$i" = "$N" ] && f=${LASTFOR:-$f}
  rm -rf "build/run-$T$i"; cp -r --reflink=auto "$p" "build/run-$T$i"
  (node test.mjs --profile="build/run-$T$i" --url="$u" --proceed --save=../../output/save --q="$Q$q" --for="$f" --size="${SIZE:-1280x720}" --shots="${SHOTS:-40,50,60,75,85}" --out="$O/$i" > "$O/$i.txt" 2>&1; rm -rf "build/run-$T$i") &
done
wait
for i in $(seq 1 "$N"); do
  l=$O/$i/log.txt
  echo "$i: bad $(grep -ciE 'rc: |EXCEPTION|abort|INVALID_|FAILED' "$l") | $(grep -oE 'race: course.*' "$l" | tail -1 | cut -c1-60) | race frame, cpu ms: $(grep -E 'screen -1 ' "$l" | sed -E 's/.*frame ([0-9.]+) ms \(worst ([0-9.]+), late ([0-9]+) of.*cpu ([0-9.]+) ms.*/\1(\2,\3)\/\4/' | tr '\n' ' ')"
done
