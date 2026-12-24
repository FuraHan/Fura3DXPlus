export PS3DEV = $(HOME)/ps3dev
export PSL1GHT = $(PS3DEV)
export PATH := $(PATH):$(PS3DEV)/bin:$(PS3DEV)/ppu/bin
ifeq ($(ED),mini)
APPID = FURA3DX01
NAME = Fura3DXPlus Mini
else
APPID = FURA3DX00
NAME = Fura3DXPlus Micro
endif
$(shell mkdir -p $(B))
CC = powerpc64-ps3-elf-gcc
ARCH = -mcpu=cell -fsigned-char -DFURA_PS3 -DAPPID='"$(APPID)"' -Ips3/inc -Icommon/inc -include ps3/inc/ps3shim.h -Ips3/gen -I$(PS3DEV)/ppu/include
PO = $(B)/rsxgl.o $(B)/plat_ps3.o $(B)/shaders.o
all: $(B)/EBOOT.BIN
# generated code, rewritten for the byte order (mkpatched.py): slow to compile, so only when it changes
ifeq ($(ED),mini)
$(B)/phys_rc.o: ps3/build/phys_rc.o # (the same for both)
	ln -f $< $@
ps3/build/phys_rc.o: ps3/gen/phys_rc.c ps3/gen/rc_runtime.h
	$(MAKE) ED=micro $@
else
$(B)/phys_rc.o: ps3/gen/phys_rc.c ps3/gen/rc_runtime.h
	$(CC) $(CFLAGS) -O1 -g0 -c $< -o $@
endif
$(B)/rc_runtime.o: ps3/gen/rc_runtime.c
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/car.o $(B)/cmapphys.o: $(B)/%.o: ps3/gen/%.c
	$(CC) $(CFLAGS) -c $< -o $@
# (in ps3/build for both editions: shaders.S names them there)
ps3/build/blit.%po: ps3/blit.%cg
	mkdir -p ps3/build
	rsx-cgc -quiet -profile rsx_$*p -bin -o $@ $< </dev/null
$(B)/shaders.o: ps3/shaders.S ps3/shaders/shaders.bin ps3/build/blit.vpo ps3/build/blit.fpo
	$(CC) -c $< -o $@
$(B)/EBOOT.BIN: $(O)
	$(CC) -o $(B)/game.elf $(O) -Wl,--wrap=rename -Wl,--gc-sections -Wl,-Map,$(B)/game.map -L$(PS3DEV)/ppu/lib -lrsx -lgcm_sys -lsysgame -lsysutil -lio -laudio -lsysmodule -lm -lrt -lsysbase -llv2
	powerpc64-ps3-elf-strip $(B)/game.elf -o $(B)/game.s.elf && sprxlinker $(B)/game.s.elf && fself $(B)/game.s.elf $@
# make C=ps3 pkg: the game and its data as one file to install (2 GB; arcade data: for your own use, not to be shared)
CID = UP0001-$(APPID)_00-0000000000000000
stage: $(B)/EBOOT.BIN
	mkdir -p $(B)/pkg/USRDIR && ln -sfn $(CURDIR)/ps3/data $(B)/pkg/USRDIR/data
	make_self_npdrm $(B)/game.s.elf $(B)/pkg/USRDIR/EBOOT.BIN $(CID) > /dev/null
	$(PYTHON) common/icon.py 320 176 $(B)/pkg/ICON0.PNG $(lastword $(shell echo $(ED) | tr a-z A-Z)) 2>/dev/null
	sfo --title "$(NAME)" --appid $(APPID) -f $(PS3DEV)/bin/sfo.xml $(B)/pkg/PARAM.SFO
pkg: stage
	python3 ../tools/leftovers.py $(B)/pkg
	pkg --contentid $(CID) $(B)/pkg/ $(B)/$(APPID).pkg > /dev/null
# make C=ps3 [ED=mini] iso: the game as a disc, for a console with custom firmware (webMAN MOD, multiMAN: the PS3ISO folder) or RPCS3. The program starts from
# /dev_bdvd and keeps its saves in dev_hdd0/game/$(APPID)SAVE. makeps3iso: github.com/bucanero/ps3iso-utils, built into ps3dev/bin. (arcade data too: not to be shared)
I = $(B)/iso
iso: stage
	mkdir -p $(I)/PS3_GAME/USRDIR && ln -sfn $(CURDIR)/ps3/data $(I)/PS3_GAME/USRDIR/data && cp $(B)/pkg/ICON0.PNG $(I)/PS3_GAME/
	make_self $(B)/game.s.elf $(I)/PS3_GAME/USRDIR/EBOOT.BIN > /dev/null
	sed 's/^\(\s*\)HG$$/\1DG/' $(PS3DEV)/bin/sfo.xml > $(B)/disc.xml && sfo --title "$(NAME)" --appid $(APPID) -f $(B)/disc.xml $(I)/PS3_GAME/PARAM.SFO
	python3 ps3/sfb.py $(APPID) $(I)/PS3_DISC.SFB
	python3 ../tools/leftovers.py $(I)
	rm -f "$(B)/$(NAME).iso" && makeps3iso -p0 $(I) "$(B)/$(NAME).iso" < /dev/null
# make C=ps3 [ED=mini] zip: the ISO and its readme in Indonesian, for testers
zip: iso
	rm -f "$(B)/$(NAME).zip" && python3 -m zipfile -c "$(B)/$(NAME).zip" ps3/BACA_DULU.txt "$(B)/$(NAME).iso"
# make C=ps3 install: into the user's own RPCS3, the data as a link; its save stays (a copy of output/save the first time)
G = $(HOME)/.config/rpcs3/dev_hdd0/game/$(APPID)
install: stage
	mkdir -p $(G)/USRDIR && cp $(B)/EBOOT.BIN $(G)/USRDIR/ && cp $(B)/pkg/ICON0.PNG $(B)/pkg/PARAM.SFO $(G)/ && ln -sfn $(CURDIR)/ps3/data $(G)/USRDIR/data
	rm -f $(G)/USRDIR/env.txt; [ -d $(G)/USRDIR/save ] || cp -r ../output/save $(G)/USRDIR/save
.PHONY: pkg stage iso zip install
