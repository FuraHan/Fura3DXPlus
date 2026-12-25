export PSPDEV = $(HOME)/pspdev
export PATH := $(PSPDEV)/bin:$(PATH)
K = $(PSPDEV)/psp/sdk
G = $(HOME)/.config/ppsspp/PSP/GAME/Fura3DXPlus
CC = psp-gcc
OPT = -O2
ARCH = -G0 -Umips -Wno-incompatible-pointer-types -fsigned-char -DFURA_PSP -D_PSP_FW_VERSION=600 -Icommon/inc -include psp/pspshim.h -Ipsp -I$(PSPDEV)/psp/include -I$(K)/include
PO = $(B)/gugl.o $(B)/plat_psp.o $(B)/rcfast_mem.o
ifdef MEMTRACE # (then rm psp/build/main.o to turn it off again)
PO += $(B)/memtrace.o
DEFS += -DMEMTRACE
WRAP = -Wl,--wrap=malloc,--wrap=free,--wrap=calloc,--wrap=realloc,--wrap=memalign
endif
ifdef PROF # (the same: rm psp/build/main.o)
PO += $(B)/prof.o
DEFS += -DPROF
WRAP += $(foreach f,__muldf3 __adddf3 __subdf3 __divdf3 sin cos tan atan atan2 pow sqrt exp log floor fmod acos asin __extendsfdf2 __truncdfsf2 car_update wpk_draw hud_draw be_draw snd_mix bgm_mix render_shadows glc_present,-Wl,--wrap=$(f))
endif
ifdef SAMPLE # (with PROF=1 and a folder of its own, B=psp/build-sample: psp/sample.c)
PO += $(B)/sample.o
DEFS += -DSAMPLE
$(filter-out %/phys_rc.o %/rcfast_mem.o %/sound.o %/bgm_ogg.o %/main.o %/plat_psp.o %/prof.o %/sample.o %/rc_runtime.o,$(SRC:%=$(B)/%.o) $(PO)) $(B)/glcore.o: ARCH += -finstrument-functions -finstrument-functions-exclude-function-list=bake,job_,wpk_pack,wpk_part,read_at,z_read,nearest # (the loader thread's)
endif
all: $(B)/EBOOT.PBP
$(B)/phys_rc.o: $(S)/phys/phys_rc.c
	$(CC) $(CFLAGS) -O1 -g0 -c $< -o $@
$(B)/rc_runtime.o: $(S)/phys/rc_runtime.c
	$(CC) $(CFLAGS) -c $< -o $@
$(S)/phys/phys_rc.c: ../src/phys/phys_rc.c psp/rcfast.py
	$(PYTHON) psp/rcfast.py $< $@ 2>&1 | grep -v "fell off end" # (the same results in a third of the code: psp/rctest.sh)
$(B)/phys_rc.o: psp/rcfast.h
$(B)/PARAM.SFO: psp/console.mk
	mksfoex -d MEMSIZE=1 'Fura3DXPlus Micro' $@
$(B)/ICON0.PNG: common/icon.py
	$(PYTHON) $< 144 80 $@ MICRO
$(B)/EBOOT.PBP: $(O) $(B)/PARAM.SFO $(B)/ICON0.PNG
	$(CC) -o $(B)/game.elf $(WRAP) $(O) -Wl,--wrap=rename -Wl,--gc-sections -Wl,-Map,$(B)/game.map -specs=$(K)/lib/prxspecs -Wl,-q,-T$(K)/lib/linkfile.prx -Wl,-zmax-page-size=128 -L$(PSPDEV)/psp/lib -L$(K)/lib $(K)/lib/prxexports.o -lpspdebug -lpspgu -lpspge -lpspdisplay -lpspctrl -lpspaudio -lpspmp3 -lpsputility -lpsppower -lpspfpu -lpspdmac -lpsprtc -lm
	psp-fixup-imports $(B)/game.elf
	psp-prxgen $(B)/game.elf $(B)/game.prx
	pack-pbp $@ $(B)/PARAM.SFO $(B)/ICON0.PNG NULL NULL NULL NULL $(B)/game.prx NULL
# make C=psp zip: the game as a folder, for a real PSP: unpack it at the top of the memory stick (a Go's own storage). Its saves: the same folder. BACA_DULU.txt: the readme, in Indonesian.
# (custom firmware gives a folder's program the extra memory MEMSIZE asks for, an ISO not by itself. Arcade data: not to be shared)
F = $(B)/folder/PSP/GAME/Fura3DXPlus
zip: $(B)/EBOOT.PBP
	mkdir -p $(F) && ln -sfn $(CURDIR)/psp/data $(F)/data && cp $(B)/EBOOT.PBP $(F)/ && cp psp/BACA_DULU.txt $(B)/folder/
	python3 ../tools/leftovers.py $(B)/folder
	rm -f "$(B)/Fura3DXPlus Micro.zip" && python3 -m zipfile -c "$(B)/Fura3DXPlus Micro.zip" $(B)/folder/BACA_DULU.txt $(B)/folder/PSP
# make C=psp iso: the game as a disc, for PPSSPP (on a real PSP only with the custom firmware's extra memory turned on). Its saves: ms0:/Fura3DXPlus.
# (needs xorriso; arcade data: not to be shared)
I = $(B)/iso
iso: $(B)/EBOOT.PBP
	mkdir -p $(I)/PSP_GAME/SYSDIR $(I)/PSP_GAME/USRDIR && ln -sfn $(CURDIR)/psp/data $(I)/PSP_GAME/USRDIR/data
	cp $(B)/game.prx $(I)/PSP_GAME/SYSDIR/EBOOT.BIN && cp $(B)/game.prx $(I)/PSP_GAME/SYSDIR/BOOT.BIN && cp $(B)/ICON0.PNG $(I)/PSP_GAME/
	mksfoex -d MEMSIZE=1 -d DISC_NUMBER=1 -d DISC_TOTAL=1 -s CATEGORY=UG -s DISC_ID=FURA00001 'Fura3DXPlus Micro' $(I)/PSP_GAME/PARAM.SFO
	printf 'FURA-00001|0123456789ABCDEF|0001|G%14s|' '' > $(I)/UMD_DATA.BIN
	python3 ../tools/leftovers.py $(I)
	xorriso -as mkisofs -quiet -f --norock -iso-level 3 -full-iso9660-filenames -allow-lowercase -relaxed-filenames -allow-multidot -omit-version-number -sysid 'PSP GAME' -A 'PSP GAME' -V FURA3DXPLUS -o "$(B)/Fura3DXPlus Micro.iso.part" $(I)
	mv "$(B)/Fura3DXPlus Micro.iso.part" "$(B)/Fura3DXPlus Micro.iso"
.PHONY: all iso zip
