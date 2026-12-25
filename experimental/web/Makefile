# The web build (README.md): . ~/emsdk/emsdk_env.sh; ../common/sync.sh web; make -j12. The site to serve ends in build/site/ (python3 serve.py).
R = ../..
S = build/src
B = build/obj
OUT = build/site
T = $(R)/third_party
DATA ?= $(R)/output/data
SRC = $(filter-out http nat punch ztnx_ipc net_stub,$(patsubst $(R)/src/%.c,%,$(wildcard $(R)/src/*.c)))
Z = adler32 crc32 inffast inflate inftrees zutil uncompr compress deflate trees
O = $(B)/phys_rc.o $(B)/rc_runtime.o $(SRC:%=$(B)/%.o) $(Z:%=$(B)/z_%.o) $(B)/main_web.o $(B)/bgm.o $(B)/loopsock.o $(B)/roomsock.o $(B)/filecache.o $(B)/net_none.o
OPT = -O2
CFLAGS = $(OPT) -std=gnu99 -pthread -ffp-contract=off -fno-strict-aliasing -w -Werror=implicit-function-declaration -DRC_FPT=double -DWMMT_EGL -DNDEBUG -DLOOP_FAR \
  -I$(S) -I$(S)/phys -I$(B) -I$(R)/platform/sdl2 -I../common -I$(T)/stb -I$(T)/dr_libs -I$(T)/zlib
LDFLAGS = $(OPT) -pthread -Wl,--wrap=fopen -sPROXY_TO_PTHREAD -sOFFSCREENCANVAS_SUPPORT -sPTHREAD_POOL_SIZE=4 -sWASMFS -sFORCE_FILESYSTEM \
  -sFULL_ES2 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sGL_ENABLE_GET_PROC_ADDRESS \
  -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=512MB -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=8MB -sDEFAULT_PTHREAD_STACK_SIZE=1MB \
  -sMODULARIZE -sEXPORT_NAME=createGame -sENVIRONMENT=web,worker -sEXPORTED_RUNTIME_METHODS=ccall,ENV,HEAP8 -sEXPORTED_FUNCTIONS=_main,_free

all: $(OUT)/game.js $(OUT)/index.html $(OUT)/page.js $(OUT)/import.js $(OUT)/audio.js $(OUT)/build.json
$(OUT)/game.js: $(O) vao.js | $(OUT)
	emcc $(LDFLAGS) --js-library vao.js $(O) -o $@
$(OUT)/%: % | $(OUT)
	cp $< $@
# the data this program fits: phys.img is of one conversion with src/phys/phys_rc.c
$(OUT)/build.json: $(DATA)/phys.img | $(OUT)
	printf '{"phys": "%s"}\n' `sha256sum < $< | cut -d' ' -f1` > $@
$(B)/from_sdl.inc: $(R)/platform/sdl2/main_sdl.c | $(B)
	awk '/^static int fc_key_of\(/,/^}/; /^static void script_check\(/,/^}/' $< > $@
	test `grep -c '^}' $@` = 2
$(B)/roomsock.o $(B)/filecache.o: $(B)/%.o: %.c | $(B)
	emcc $(CFLAGS) -MMD -c $< -o $@
$(B)/main_web.o: main_web.c $(B)/from_sdl.inc
	emcc $(CFLAGS) -MMD -c $< -o $@
$(B)/phys_rc.o: $(R)/src/phys/phys_rc.c $(S)/phys/rc_runtime.h $(S)/phys/rc_addr.h $(wildcard $(S)/phys/rc_fn.h) | $(B)
	emcc $(CFLAGS) -c $< -o $@
$(B)/rc_runtime.o: $(S)/phys/rc_runtime.c | $(B)
	emcc $(CFLAGS) -MMD -c $< -o $@
# (the music player's pthread branch, and no ffmpeg pipe: as on Android)
$(B)/bgm.o: $(R)/platform/sdl2/bgm.c | $(B)
	emcc $(CFLAGS) -D__ANDROID__ -c $< -o $@
# (no video recording: no ffmpeg here)
$(B)/capture.o: CFLAGS += -D__ANDROID__
# (the versus network inside this page: loopsock.h for netsock.h)
$(B)/net.o $(B)/stun.o $(B)/vs_host.o: CFLAGS += -I../common/loopinc -DNETSOCK_H -include ../common/loopsock.h
$(B)/%.o: $(S)/%.c | $(B)
	emcc $(CFLAGS) -MMD -c $< -o $@
$(B)/%.o: ../common/%.c | $(B)
	emcc $(CFLAGS) -MMD -c $< -o $@
$(B)/z_%.o: $(T)/zlib/%.c | $(B)
	emcc $(CFLAGS) -c $< -o $@
$(B) $(OUT):
	mkdir -p $@
clean:
	rm -rf $(B) $(OUT)
.PHONY: all clean
-include $(wildcard $(B)/*.d)
