#!/bin/bash
# rctest.sh [FRAMES]: the physics as rcfast.py writes it against the plain ones, on the PC: every race's memory must be the same, bit by bit
E=$(cd "$(dirname "$0")/.." && pwd); T=${TMPDIR:-/tmp}/rctest; N=${1:-1500}; mkdir -p $T; cd "$T" || exit 1
S=$E/psp/build/src; I="-I$S -I$S/phys -I$E/psp -w -std=gnu99 -O1 -fno-strict-aliasing -ffp-contract=off -ffunction-sections -DRC_FPT=float -DFURA_LITE"
python3 $E/psp/rcfast.py $E/../src/phys/phys_rc.c $T/fast.c || exit 1
[ plain.o -nt $E/../src/phys/phys_rc.c ] || cc $I -c $E/../src/phys/phys_rc.c -o plain.o & cc $I -c fast.c -o fast.o & cc $I -c $E/psp/rcfast_mem.c -o mem.o &
cc $I -DRC_LOG_FAR -c $S/phys/rc_runtime.c -o rt.o & cc $I -c $S/car.c -o car.o & cc $I -c $E/psp/rctest.c -o t.o & cc $I -c $E/stubs.c -o stubs.o & wait
cc plain.o rt.o car.o t.o stubs.o -Wl,--gc-sections -lm -o plain && cc fast.o mem.o rt.o car.o t.o stubs.o -Wl,--gc-sections -lm -o fast || exit 1
R=(); R=("0 103 209" "8 108 205" "11 111 212" "14 114 201" "303 300" "307 309" "405 403" "500 508" "509 511" "510 514" "501 312" "203 409")
run() { ./$1 $E/../output/data $N ${R[$2]} > $1.$2 2> $1.$2.err; }
KEY=$(cat plain.o car.o t.o rt.o stubs.o | md5sum)$N # (the plain ones' sums are kept as long as nothing they come from changes)
[ "$(cat key 2> /dev/null)" = "$KEY" ] || { for i in "${!R[@]}"; do run plain $i & done; wait; echo "$KEY" > key; }
for i in "${!R[@]}"; do run fast $i & done; wait
for i in "${!R[@]}"; do cmp -s plain.$i fast.$i && echo "same: ${R[$i]} ($(wc -l < fast.$i) sums)" || { echo "DIFFERENT: ${R[$i]}"; diff plain.$i fast.$i | head -4; tail -2 fast.$i.err; }; done
