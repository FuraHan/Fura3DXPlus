#!/bin/bash
# cities.sh ps3|psp OUTDIR N...: one short race on the course N steps to the right in the time attack's list, screenshots and log kept in OUTDIR/N
E=$(cd "$(dirname "$0")/.." && pwd); C=$1; O=${2:?}; shift 2
for n in "$@"; do
  s="3:@OK;1:@OK;37:@OK;26:@OK;28:@OK;37:@OK;10:@OK;"; for ((i = 0; i < n; i++)); do s+="12:@RIGHT;"; done
  "$E/common/run.sh" $C 100 "MT3DX_SCRIPT=${s}0:@OK+" MT3DX_AUTODRIVE=1 WMMT_PILOT=1 MT3DX_SHOT=$((n + 24)),$((n + 32)),$((n + 38)) MT3DX_AUTOQUIT=$((n + 39)) > /dev/null 2>&1
  mkdir -p "$O/$n"; cp "$E/$C/build/out/log.txt" "$E/$C/build/out/"*.png "$O/$n/"
done
