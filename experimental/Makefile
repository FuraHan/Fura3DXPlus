# The whole game for a console: make C=ps3|psp (after common/sync.sh $C). See README.md.
C ?= ps3
# the edition: micro (Lite's code) or mini (Full's: local multi, NPC versus, free roam; PS3 only)
ED ?= micro
PYTHON ?= ../.super3dx/venv/bin/python
# the arcade x87 maths: double is bit-exact; float (PSP: no doubles in its FPU) gave the same 900 frames in linux/probe_f
FPT ?= $(if $(filter psp,$(C)),float,double)
SRC = anm app bind car cardkey ffb ghost haptic hud lights lobby menu net stun vs_host pose render savedata sound spark stagefx tarank title trail
Z = adler32 crc32 inffast inflate inftrees zutil uncompr compress deflate trees
ifeq ($(ED),mini)
SRC += ai cmapphys dlc track collide freecam capture replay
B = $(C)/build-mini
EDDEF =
else
B = $(C)/build
EDDEF = -DFURA_LITE
endif
S = $(C)/build/src
T = ../third_party
DEFS = -DRC_FPT=$(FPT) $(EDDEF) -DWMMT_GLC -DNDEBUG
INCS = -Icommon -I$(S) -I$(S)/phys -I../platform/sdl2 -I$(T)/khronos -I$(T)/stb -I$(T)/dr_libs -I$(T)/zlib
OPT = -O2
CFLAGS = -g $(OPT) -std=gnu99 -ffp-contract=off -fno-strict-aliasing -ffunction-sections -fdata-sections -w -Werror=implicit-function-declaration $(ARCH) $(DEFS) $(INCS)
O = $(B)/phys_rc.o $(SRC:%=$(B)/%.o) $(Z:%=$(B)/z_%.o) $(B)/rc_runtime.o $(B)/main.o $(B)/glcore.o $(B)/bgm_ogg.o $(B)/net_none.o $(B)/loopsock.o $(PO)

include $(C)/console.mk

$(B)/car.o: DEFS += -DWMMT_EGL # (the arcade's own driver, for Free Cam's AUTO PILOT and a paused versus race: every other platform has it)
# (the versus's network inside this machine: loopsock.h for netsock.h)
$(B)/net.o $(B)/stun.o $(B)/vs_host.o: ARCH += -Icommon/loopinc -DNETSOCK_H -include common/loopsock.h
$(B)/%.o: $(S)/%.c
	$(CC) $(CFLAGS) -MMD -c $< -o $@
$(B)/%.o: common/%.c
	$(CC) $(CFLAGS) -MMD -c $< -o $@
$(B)/%.o: $(C)/%.c
	$(CC) $(CFLAGS) -MMD -c $< -o $@
$(B)/z_%.o: $(T)/zlib/%.c
	$(CC) $(CFLAGS) -c $< -o $@
-include $(wildcard $(B)/*.d)
