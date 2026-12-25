#!/bin/bash
# [C=psp] modes.sh OUTDIR ED:NAME...: each mode raced once in the test emulator, its log and screenshots in OUTDIR/ED-NAME; prints a line a mode. JOB=n: another RPCS3 beside it
E=$(cd "$(dirname "$0")/.." && pwd); O=$1; shift
M0="3:@OK;1:@OK;37:@OK;26:@OK;28:@OK;37:@OK;"; L="10:@LEFT;"; R="12:@RIGHT;"; DRIVE="MT3DX_AUTODRIVE=1 MT3DX_AUTOPILOT=1"
for t in "$@"; do
  ed=${t%%:*}; n=${t#*:}; Q=75
  M=$M0; G=(); [ $ed = mini ] && M="3:@OK;1:@OK;" G=(MT3DX_GOTO=10) # (Full's main menu is another one)
  T=; TE=$L; GH=$L$L; ST=$L$L$L; [ $ed = mini ] && T="10:@RIGHT;10:@RIGHT;10:@RIGHT;" TE="10:@RIGHT;10:@RIGHT;" GH="10:@RIGHT;" ST=
  case $n in
    story_win)  a=("MT3DX_SCRIPT=${M}${ST}0:@OK+;" MT3DX_STORY_KM=1 MT3DX_STORY_WIN=1 $DRIVE MT3DX_SHOT=32,45,60,72,85) Q=90;;
    story_lose) a=("MT3DX_SCRIPT=${M}${ST}0:@OK+;" MT3DX_STORY_KM=1 MT3DX_STORY_WIN=0 $DRIVE MT3DX_SHOT=32,45,60,72,85) Q=90;;
    free)       a=("MT3DX_SCRIPT=${M}10:@DOWN;10:@OK;0:@OK+" $DRIVE MT3DX_KMLOG=1 MT3DX_SHOT=20,45,60,70);;
    openroam)   a=("MT3DX_SCRIPT=${M}10:@UP;10:@OK;0:@OK+" $DRIVE MT3DX_KMLOG=1 MT3DX_SHOT=20,45,60,70);;
    freeback)   a=("MT3DX_SCRIPT=${M}10:@DOWN;10:@OK;38:@BACK;10:@LEFT;10:@LEFT;10:@LEFT;0:@OK+" $DRIVE MT3DX_KMLOG=1 MT3DX_SHOT=20,45,60,70);; # (free drive left on its area select, then a race: its goal must not be free drive's 999 km)
    ghost)      a=("MT3DX_SCRIPT=${M}${GH}0:@OK+" $DRIVE MT3DX_SHOT=32,45,60,72);;
    ten)        a=("MT3DX_SCRIPT=${M}${TE}0:@OK+" $DRIVE MT3DX_SHOT=32,45,60,72);;
    tenfast)    a=("MT3DX_SCRIPT=${M}${TE}0:@OK+" MT3DX_AUTODRIVE=1 WMMT_PILOT=1 MT3DX_SHOT=$(seq -s, 20 6 74));; # (flat out: rivals are beaten)
    ta*|night*) r=; for ((i = 0; i < ${n##*[a-z]}; i++)); do r+=$R; done; z="13:@RIGHT;"; [ ${n%%[0-9]*} = night ] && z= # (the save's last zone is the night)
                a=("MT3DX_SCRIPT=${M}${T}10:@OK;${r}12:@OK;${z}0:@OK+" $DRIVE MT3DX_SHOT=38,48,58) Q=60;;
    fast*)      r=; for ((i = 0; i < ${n#fast}; i++)); do r+=$R; done
                a=("MT3DX_SCRIPT=${M}${T}10:@OK;${r}12:@OK;${z=13:@LEFT;}0:@OK+" MT3DX_AUTODRIVE=1 WMMT_PILOT=1 MT3DX_SHOT=$(seq -s, 25 4 73)) Q=75;; # (flat out: the AUTOPILOT keeps the speed it starts with, 114 km/h. z= at night)
    finish)     a=("MT3DX_SCRIPT=${M}${T}10:@OK;12:@OK;0:@OK+" WMMT_TA_GOAL=900 $DRIVE MT3DX_SHOT=50,58,66,72) Q=75;; # (the goal 900 m on: a result to save; then KEEP=1 with any mode)
    lpause*)    a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=${n#lpause}:race MT3DX_LOCAL_AUTOGAS=1 MT3DX_PAUSE_TEST=2 MT3DX_SHOT=22,28) Q=30;;
    bench)      a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=4:cpu_bench MT3DX_SHOT=20,40,60,80,100,110,120,130,140,150) Q=155;; # (four CPU cars to the goal and the results)
    local*)     a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=${n#local}:race MT3DX_LOCAL_AUTOGAS=1 MT3DX_SHOT=20,35,50) Q=52;;
    setup*)     a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=${n#setup}:setup MT3DX_SHOT=16,22) Q=24;;
    car*)       a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=${n#car}:car MT3DX_SHOT=18,24) Q=26;;
    npc)        a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_LOCAL_TEST=2:npc_race $DRIVE MT3DX_SHOT=20,35,50) Q=52;;
    roam*)      a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_GOTO=60 MT3DX_FR_MAP=${n#roam} $DRIVE MT3DX_SHOT=30,45) Q=47;;
    replay)     a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_GOTO=60 MT3DX_FR_MAP=0 $DRIVE MT3DX_REPLAY=600:4:2 MT3DX_REPLAY_LEAVE=600 MT3DX_SHOT=22,26,29,38,55) Q=57;;
    freecam)    a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_GOTO=60 MT3DX_FR_MAP=0 $DRIVE MT3DX_FREECAM=400:1:1 MT3DX_FREECAM_PHOTO=600 MT3DX_SHOT=32,38,45) Q=47;;
    keys*)      r=; sh=; k=${n#keys}; for ((i = 0; i < ${#k}; i++)); do case ${k:i:1} in O) b=OK;; R) b=RIGHT;; L) b=LEFT;; U) b=UP;; D) b=DOWN;; B) b=BACK;; P) b=PAUSE;; esac; r+="99:@$b;"; sh+=,$((3 + i)).9; done
                G=(); a=("MT3DX_SCRIPT=3:@OK;1:@OK;$r" MT3DX_SHOT=${sh#,},$((i + 6))) Q=$((i + 7));; # (buttons from the main menu, a picture after each: keysORO)
    screen*)    a=("MT3DX_SCRIPT=3:@OK;1:@OK" MT3DX_GOTO=${n#screen} MT3DX_SHOT=16) Q=18;;
    *) echo "no mode $n"; continue;;
  esac
  ED=$ed "$E/common/run.sh" ${C:-ps3} $((Q + ${LOAD:-40})) "${G[@]}" "${a[@]}" MT3DX_AUTOQUIT=$Q "${X[@]}" $EXTRA > /dev/null 2>&1
  [ $ed = mini ] && b=build-mini || b=build
  D=$O/$ed-$n; rm -rf "$D"; mkdir -p "$D"; cp "$E/${C:-ps3}/$b/out$JOB/"{log.txt,*.png} "$D/" 2>/dev/null
  l=$D/log.txt; echo "$ed $n: $(grep -q '^bye' $l && echo ended || echo "NOT ENDED: $(tail -1 $l)") | bad: $(grep -ciE '^rc:|no mem|fail|unreadable' $l) | race $(grep -E 'screen -1 ' $l | grep -oE 'frame [0-9.]+' | cut -d' ' -f2 | sort -n | sed -n '1p;$p' | tr '\n' ' ')ms | free $(grep -oE 'main free [0-9]+' $l | cut -d' ' -f3 | sort -n | head -1) KB | map $(grep track_open $l | tail -1 | cut -d" " -f2-5) | screens $(grep -oE 'screen -?[0-9]+  frame' $l | cut -d' ' -f2 | uniq | tr '\n' ' ')"
done
