#!/bin/bash
# rpcs3.sh SELF: RPCS3 for tests, with a home of its own (ps3/home), so a window the user has open does not matter
H=$(cd "$(dirname "$0")" && pwd)/home$JOB
# REAL=1: as strict as RPCS3 can be made: the console's disc and disk speed, its order of commands, no shortcut in drawing or maths. (Its memory is always the
# console's, 213 MB. Not to be had: the processor's speed, and the RSX working on while the game does)
if [ "$REAL" ]; then
  o=(); while IFS= read -r l; do [ "$l" ] && o+=(-e "s|^  ${l%%: *}: .*|  $l|"); done <<'X'
Emulate BD-ROM Read Speed: true
Emulate HDD Read Speed: true
RSX FIFO Fetch Accuracy: PS3
Accurate RSX reservation access: true
Accurate Cache Line Stores: true
PPU Accurate Non-Java Mode: true
PPU Accurate Vector NaN Values: true
PPU Set FPCC Bits: true
Strict Rendering Mode: true
Strict Texture Flushing: true
Disable FIFO Reordering: true
Disable Vertex Cache: true
Handle RSX Memory Tiling: true
Emulate Extended Depth Range: true
Emulate Special Depth Comparison: true
Read Color Buffers: true
Read Depth Buffer: true
Write Color Buffers: true
Write Depth Buffer: true
Resolution: 1280x720
X
  [ "$SD" ] && o+=(-e 's|^  Resolution: .*|  Resolution: 720x480|' -e 's|^  Aspect ratio: .*|  Aspect ratio: 4:3|') # (SD=1: an old television, as a tester has)
  sed "${o[@]}" $H/config/rpcs3/config.yml > $H/real.yml && set -- --config $H/real.yml "$@"
fi
XDG_CONFIG_HOME=$H/config XDG_CACHE_HOME=$H/cache exec ~/Applications/rpcs3.appimage --no-gui "$@"
