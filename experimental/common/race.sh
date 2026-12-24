#!/bin/bash
# race.sh ps3|psp N SECONDS "NAME=value"...: into a race on the course N steps right in the time attack's list, then SECONDS in all
C=$1; N=$2; T=$3; shift 3; E=$(cd "$(dirname "$0")/.." && pwd)
s="3:@OK;1:@OK;37:@OK;26:@OK;28:@OK;37:@OK;10:@OK;"; for ((i = 0; i < N; i++)); do s+="12:@RIGHT;"; done
exec "$E/common/run.sh" $C $((T + 40)) "MT3DX_SCRIPT=${s}0:@OK+" MT3DX_AUTODRIVE=1 WMMT_PILOT=1 MT3DX_AUTOQUIT=$T "$@"
