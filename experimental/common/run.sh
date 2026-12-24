#!/bin/bash
# [ED=mini] [JOB=2] run.sh ps3|psp SECONDS ["NAME=value"...]: (in <console>/home$JOB, not the user's own emulator) one emulator run with the MT3DX_* hooks given, on a copy of the saves. Stops when the game
# says bye, or after SECONDS; only what this script started is stopped (its own process group). Then: the log, screenshots as PNG.
E=$(cd "$(dirname "$0")/.." && pwd); C=$1; T=$2; shift 2
if [ $C = ps3 ]; then
  [ "$ED" = mini ] && { APP=FURA3DX01; B=$E/ps3/build-mini; } || { APP=FURA3DX00; B=$E/ps3/build; }
  H=$E/ps3/home$JOB; D=$H/config/rpcs3/dev_hdd0/game/$APP/USRDIR; mkdir -p $D; cp "${BIN:-$B/EBOOT.BIN}" $D/EBOOT.BIN
  CMD=("$E/ps3/rpcs3.sh" $D/EBOOT.BIN); EMULOG=$H/cache/rpcs3/RPCS3.log; SAME="ps3/home$JOB/config.*EBOOT.BIN"; OUT=$B/out$JOB
  # (ISO=1: the disc made by "make iso", its saves where it keeps them: none the first time, and then no env.txt either: the game must make the folder)
  [ "$ISO" ] && { D=$H/config/rpcs3/dev_hdd0/game/${APP}SAVE/USRDIR; CMD=("$E/ps3/rpcs3.sh" "$(ls $B/*.iso)"); SAME="^none$"; }
else
  H=$E/psp/home$JOB; D=$H/config/ppsspp/PSP/GAME/Fura3DXPlus; B=$E/psp/build; OUT=$B/out$JOB; mkdir -p $D $H/config/ppsspp/PSP/SYSTEM # (not the user's own PPSSPP: their save is there)
  [ -f $H/config/ppsspp/PSP/SYSTEM/ppsspp.ini ] || cp ~/.config/ppsspp/PSP/SYSTEM/ppsspp.ini $H/config/ppsspp/PSP/SYSTEM/
  cp "${BIN:-$B/EBOOT.PBP}" $D/EBOOT.PBP
  # REAL=1: a PSP Go's memory (51 MB, PPSSPP has 56; the screenshots' own 0.5 MB aside), a disc's speed (the ISO only). SOFT=1: PPSSPP's own drawing, nearer to the GE's, far slower. CLOCK=222: slower than any
  # (PPSSPP's processor never waits for memory, so its frame times are too good)
  [ "$REAL" ] && set -- "$@" HOLD_KB=4608
  sed -i -e "s/^IOTimingMethod = .*/IOTimingMethod = $([ "$REAL" ] && echo 2 || echo 0)/" -e "s/^SoftwareRenderer = .*/SoftwareRenderer = $([ "$SOFT" ] && echo True || echo False)/" -e "s/^CPUSpeed = .*/CPUSpeed = ${CLOCK:-0}/" $H/config/ppsspp/PSP/SYSTEM/ppsspp.ini
  export XDG_CONFIG_HOME=$H/config
  [ "$HEAR" ] && { NS=$(pactl load-module module-null-sink sink_name=fura_test$JOB); trap 'pactl unload-module $NS' EXIT; export PULSE_SINK=fura_test$JOB SDL_AUDIODRIVER=pulseaudio; } # (HEAR=1: what the emulator plays, into a silent output of its own, as heard.raw: s16, 44.1 kHz stereo)
  [ -d $E/psp/ppsspp ] || (mkdir $E/psp/ppsspp && cd $E/psp/ppsspp && ~/Applications/ppsspp.appimage --appimage-extract > /dev/null)
  # (a /dev/shm of its own: PPSSPP counts its copies there and mutes all but the first, and one that is killed stays counted: that muted the user's own)
  CMD=(bwrap --dev-bind / / --tmpfs /dev/shm --die-with-parent $E/psp/ppsspp/AppDir/bin/PPSSPPSDL --windowed $D/EBOOT.PBP); EMULOG=; SAME="psp/home$JOB/config.*EBOOT.PBP"
  [ "$ISO" ] && { D=$H/config/ppsspp/Fura3DXPlus; mkdir -p $D; CMD[${#CMD[@]}-1]=$(ls $B/*.iso); SAME="^none$"; }
fi
[ "$ISO" ] || ln -sfn "${DATA:-$E/$C/data}" $D/data; [ "$KEEP$ISO" ] || { rm -rf $D/save; cp -r "$E/../output/save" $D/save; }; rm -rf $D/shots $D/log.txt $D/audio.raw; # (KEEP=1: the last run's save)
[ "$ISO" ] && [ ! -d $D ] || printf '%s\n' "$@" > $D/env.txt
[ "$VOL" ] && sed -i "s/^volume.*/volume $VOL/" $D/save/option
case "$*" in *AUDIO_DUMP*) sed -i 's/^volume.*/volume 10 10 10 10/' $D/save/option; echo MT3DX_AUDIO=1 >> $D/env.txt;; esac # (a scripted run is silent otherwise)
pgrep -f "$SAME" > /dev/null && { echo "an emulator is already running"; exit 1; }
export FURA_RUN=run$$; TAG=$FURA_RUN
"${CMD[@]}" > "$B/emu$JOB.out" 2>&1 & P=$!
[ "$HEAR" ] && { timeout $((T + 5)) parec -d fura_test$JOB.monitor --format=s16le --rate=44100 --channels=2 > "$B/heard$JOB.raw" & R=$!; }
unset FURA_RUN
mine() { grep -lsz "^FURA_RUN=$TAG$" /proc/[0-9]*/environ | cut -d/ -f3; } # what this run started, the AppImage's mount too
trap 'i=999999' TERM # (cut short by `timeout`: what it started is stopped all the same)
for ((i = 0; i < T * 2; i++)); do sleep 0.5; grep -q '^bye' $D/log.txt 2>/dev/null && break; kill -0 $P 2>/dev/null || break; done
kill -TERM $(mine) 2>/dev/null; for i in 1 2 3 4 5 6; do sleep 0.3; [ -z "$(mine)" ] && break; done; kill -KILL $(mine) 2>/dev/null; wait $P 2>/dev/null
[ "$HEAR" ] && kill $R 2>/dev/null
O=$OUT; rm -rf "$O"; mkdir -p "$O"; [ "$HEAR" ] && mv "$B/heard$JOB.raw" "$O/heard.raw"; cp $D/log.txt "$O/" 2>/dev/null; [ -f $D/audio.raw ] && mv $D/audio.raw "$O/"; [ -f "$EMULOG" ] && cp "$EMULOG" "$O/emu.log"
for f in $D/shots/*.ppm; do [ -f "$f" ] && ffmpeg -v error -y -i "$f" "$O/$(basename "${f%.ppm}").png"; done; ls "$O"
