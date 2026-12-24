#!/bin/bash
# linux.sh DATA OUT SECONDS ["NAME=value"...]: the same scripted run on the PC's Lite build, for a reference
D=$1; O=$2; T=$3; shift 3; R=$(cd "$(dirname "$0")/../.." && pwd); rm -rf "$O"; mkdir -p "$O"; cp -r "$R/output/save" "$O/save"
env WMMT_NO_HQ=1 WMMT_ANISO=1 WMMT_LODBIAS=0 WMMT_NO_SHARPEN=1 WMMT_NO_OVERHEAD=1 SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=offscreen MT3DX_SHOT_DIR="$O" "$@" timeout $T "$R/build/linux-lite/Fura3DXPlusLite" "$D" --save "$O/save" --size 1280x720 > "$O/log.txt" 2>&1
for f in "$O"/*.ppm; do ffmpeg -v error -y -i "$f" "${f%.ppm}.png" && rm "$f"; done
