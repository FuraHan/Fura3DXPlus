#!/bin/bash
# side.sh OUT.png A.png B.png...: the pictures side by side, each fitted into 640x360
o=$1; shift; n=$#; i=(); f=""; k=0
for p in "$@"; do i+=(-i "$p"); f+="[$k]scale=640:360:force_original_aspect_ratio=decrease,pad=640:360:-1:-1:gray[p$k];"; k=$((k + 1)); done
for ((k = 0; k < n; k++)); do f+="[p$k]"; done
ffmpeg -v error -y "${i[@]}" -filter_complex "${f}hstack=$n" "$o"
