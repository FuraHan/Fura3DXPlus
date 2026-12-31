# Fura3DXPlus for Nintendo Switch (homebrew)
#
# Builds Fura3DXPlus.nro from the shared src/, the dedicated Switch frontend
# (platform/switch/main_switch.c), and the SDL2 audio/movie/wheel helpers,
# using devkitPro's devkitA64 + libnx + switch-sdl2 + switch-mesa.
#
#   make -C platform/switch
#
# The generated tables and recompiled physics must already exist: run
#   python build.py data <your legally obtained dump folder>
# once on this machine. The converted game data is NOT built into the NRO;
# copy it beside the NRO on the SD card (see docs/SWITCH.md).
#
# Installed layout (like any other homebrew):
#   sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro
#   sdmc:/switch/Fura3DXPlus/data/...
#   sdmc:/switch/Fura3DXPlus/save/...   (created on first run)

.SUFFIXES:
.DEFAULT_GOAL := all

TOPDIR ?= $(CURDIR)

ifeq ($(strip $(DEVKITPRO)),)
ifneq ($(wildcard $(TOPDIR)/.devkitpro/opt/devkitpro/libnx/switch_rules),)
export DEVKITPRO := $(TOPDIR)/.devkitpro/opt/devkitpro
export DEVKITA64 := $(DEVKITPRO)/devkitA64
else
$(error "DEVKITPRO is not set. Install devkitPro (https://devkitpro.org/wiki/Getting_Started/devkitPro) and build from its msys2 shell, or on Linux/macOS with DEVKITPRO exported (or run python3 platform/switch/build_switch.py on Linux).")
endif
endif

include $(DEVKITPRO)/libnx/switch_rules

# ----------------------------------------------------------------------------
# project metadata and sources
# ----------------------------------------------------------------------------
USE_DEKO3D	?=	1
FURA_LITE	?=	0

ifeq ($(USE_DEKO3D),1)
ifeq ($(DEBUG_BENCH),1)
APP_TITLE	:=	Fura3DXPlus-dk-debug
APP_TITLEID	:=	0100F4A03D00DC00
TARGET	:=	Fura3DXPlus-dk-debug
BUILD	:=	build-dk-debug
DEFINES	+=	-DFURA_SWITCH_DEBUG
else ifeq ($(FURA_LITE),1)
APP_TITLE	:=	Fura3DXPlus Lite
APP_TITLEID	:=	0100F4A03D000001
TARGET	:=	Fura3DXPlusLite
BUILD	:=	build-lite
DEFINES	+=	-DFURA_LITE
else
APP_TITLE	:=	Fura3DXPlus
APP_TITLEID	:=	0100F4A03D000000
TARGET	:=	Fura3DXPlus
BUILD	:=	build
endif
GFX_DEF		:=	-DWMMT_DK
GFX_LIBS	:=	-lSDL2 -ldeko3d -lcurl -lz -lnx -lm -lpthread -lstdc++
EXCL_CFILES	:=	main_sdl.c net_stub.c
else
ifeq ($(DEBUG_BENCH),1)
APP_TITLE	:=	Fura3DXPlus-debug
APP_TITLEID	:=	0100F4A03D00DB00
TARGET	:=	Fura3DXPlus-debug
BUILD	:=	build-debug
DEFINES	+=	-DFURA_SWITCH_DEBUG
else ifeq ($(FURA_LITE),1)
APP_TITLE	:=	Fura3DXPlus Lite
APP_TITLEID	:=	0100F4A03D000001
TARGET	:=	Fura3DXPlusLite-mesa
BUILD	:=	build-lite-mesa
DEFINES	+=	-DFURA_LITE
else
APP_TITLE	:=	Fura3DXPlus-mesa
APP_TITLEID	:=	0100F4A03D000000
TARGET	:=	Fura3DXPlus-mesa
BUILD	:=	build-mesa
endif
GFX_DEF		:=	-DWMMT_EGL
GFX_LIBS	:=	$(SDL_LIBS) -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lcurl -lz -lnx -lm -lpthread -lstdc++
EXCL_CFILES	:=	main_sdl.c net_stub.c dkgl.c dkgl_dksh.c
endif
ifeq ($(FURA_LITE),1)
EXCL_CFILES	+=	ai.c dlc.c cardlc.c track.c collide.c cmapphys.c freecam.c camhit.c capture.c replay.c toogg.c music.c livery.c
endif
APP_AUTHOR	:=	FuraHan
APP_VERSION	:=	1.8.0
NACPFLAGS	+=	--titleid=$(APP_TITLEID)

# switch_rules' template discovers .c files only in these directories (not
# recursively): the shared game, the generated physics, the SDL2 media/wheel
# helpers, and platform/switch/. main_sdl.c and net_stub.c are filtered out
# below because main_switch.c and net.c provide the Switch implementations.
SOURCES	:=	../../src ../../src/phys ../../platform/sdl2 ../../platform/switch
INCLUDES:=	../../platform/switch/include ../../platform/switch \
		../../src ../../src/phys ../../platform/sdl2 \
		../../third_party/stb

# ----------------------------------------------------------------------------
# devkitA64 / switch-sdl2 / switch-mesa
# ----------------------------------------------------------------------------
ARCH	:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -ftls-model=local-exec

SDL2_CONFIG	?=	$(DEVKITPRO)/portlibs/switch/bin/sdl2-config
SDL_CFLAGS	:=	$(shell $(SDL2_CONFIG) --cflags 2>/dev/null)
SDL_LIBS	:=	$(shell $(SDL2_CONFIG) --libs 2>/dev/null)

# Force-include platform/switch/nxport.h for thread-safe pread() and switch-mesa
# GLES2 performance shims while keeping upstream src/ files unmodified.
CFLAGS	:=	-g -O3 -std=gnu99 -ffp-contract=off -ffunction-sections -fdata-sections $(ARCH) $(DEFINES) $(SDL_CFLAGS) \
		-D__SWITCH__ -DRC_FPT=double $(GFX_DEF) -DNDEBUG \
		-include $(TOPDIR)/nxport.h
CFLAGS	+=	$(INCLUDE)
CXXFLAGS:=	$(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS	:=	-g $(ARCH)

WRAP_FLAGS := \
	-Wl,--wrap=bind_name \
	-Wl,--wrap=bind_axis_name \
	-Wl,--wrap=render_screen_env \
	-Wl,--wrap=fopen \
	-Wl,--wrap=rename

LDFLAGS	=	-specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections $(WRAP_FLAGS) -Wl,-Map,$(notdir $*.map)

# The GLES2 stack is switch-mesa (default) or native deko3d (USE_DEKO3D=1).
LIBS	:=	$(GFX_LIBS)
LIBDIRS	:=	$(PORTLIBS) $(LIBNX)

# ----------------------------------------------------------------------------
# standard devkitPro two-pass Makefile (outer pass creates the build dir,
# inner pass compiles and links)
# ----------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(filter-out $(EXCL_CFILES),$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c))))
CPPFILES	:=
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export LD	:=	$(CXX)
export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o) $(addsuffix .o,$(BINFILES))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(PORTLIBS)/include/SDL2 -I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

# Add a custom icon.jpg next to this Makefile to replace libnx's default tile.
# Both paths must be absolute: NROFLAGS is exported to the inner make, whose
# CURDIR is platform/switch/build, not platform/switch.
ICON	?=	$(if $(wildcard $(CURDIR)/icon.jpg),$(CURDIR)/icon.jpg,$(LIBNX)/default_icon.jpg)
export SWITCH_ICON	:=	$(ICON)
export NROFLAGS	+=	--icon=$(ICON) --nacp=$(CURDIR)/$(TARGET).nacp

.PHONY: preflight $(BUILD) clean all

preflight:
	@for f in ../../src/phys/phys_rc.c ../../src/phys/rc_addr.h ../../src/cardb.h ../../src/halodb.h; do \
		test -f "$$f" || { echo "missing $$f"; echo "run: python build.py data <your dump folder>"; exit 1; }; \
	done
	@test -x "$(SDL2_CONFIG)" || { echo "switch-sdl2 not found at $(SDL2_CONFIG)"; echo "run: pacman -S switch-sdl2 switch-mesa"; exit 1; }
	@test -f "$(PORTLIBS)/include/GLES2/gl2.h" || { echo "switch-mesa GLES2 headers not found"; echo "run: pacman -S switch-mesa"; exit 1; }
	@test -f "$(PORTLIBS)/include/zlib.h" || { echo "switch-zlib not found at $(PORTLIBS)"; echo "run: pacman -S switch-zlib"; exit 1; }

all: preflight $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf

else

.PHONY: all

DEPENDS	:=	$(OFILES:.o=.d)

all: $(OUTPUT).nro

$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp $(SWITCH_ICON)

$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
