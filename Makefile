# GTA2 for TreeFrogUI handhelds (mipsel): cross build, run inside the build container (see scripts/fetch_and_build.sh).
#
# CORE  gta2_re checkout at the pinned commit, with the patch series applied (fetched by scripts/fetch_and_build.sh;
#       it is NOT part of this repository)
# SDL   static SDL 1.2 for mipsel (built into the container image, see docker/Dockerfile)
# src/        our code: software rasteriser, SDL front end, unaligned-access fixup, heap statistics
# src/shim/   Win32, DirectInput, Miles, Bink, video-driver stand-ins (adapted from gta2-browser, MIT, see src/shim/LICENSE.gta2-browser)
# src/compat/ Win32/DirectInput/CRT header stand-ins (adapted from gta2-browser, MIT)
CROSS   ?= mipsel-linux-gnu-
CXX      = ccache $(CROSS)g++
OPT     ?= -Os
ARCH     = -mips32r2 -mhard-float -EL
CORE    ?= build/gta2_re
SDL     ?= /opt/sdl-mipsel
OUT     ?= build/out

INCS     = -include src/compat/port_prefix.h -Isrc/compat -I$(CORE)/Source -I$(CORE) -Isrc -Isrc/shim -I$(OUT)/case-aliases
# -w silences the (huge) warning volume of the decompiled sources
CXXFLAGS = $(ARCH) $(OPT) -std=gnu++14 -fshort-wchar -fms-extensions -fpermissive -fno-strict-aliasing -fwrapv \
           -fno-delete-null-pointer-checks -fno-builtin-wcslen -DGTA2_PORT=1 -D_CRT_SECURE_NO_WARNINGS \
           -w $(INCS) -I$(SDL)/include/SDL -I$(SDL)/include $(EXTRA)
LDFLAGS  = $(ARCH) -static -Wl,--gc-sections -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
           -Wl,--wrap=memalign -Wl,--wrap=posix_memalign -Wl,--wrap=fgetc
LIBS     = -L$(SDL)/lib -lSDL -lm -lpthread

GAME_SRC = $(addprefix $(CORE)/,$(shell cat sources.txt))
SHIM_SRC = $(wildcard src/shim/*.cpp)
OWN_SRC  = $(filter-out src/rast_ref.cpp,$(wildcard src/*.cpp))

GAME_OBJ = $(patsubst $(CORE)/Source/%.cpp,$(OUT)/obj/game/%.o,$(GAME_SRC))
SHIM_OBJ = $(patsubst src/shim/%.cpp,$(OUT)/obj/shim/%.o,$(SHIM_SRC))
OWN_OBJ  = $(patsubst src/%.cpp,$(OUT)/obj/own/%.o,$(OWN_SRC))
ALL_OBJ  = $(GAME_OBJ) $(SHIM_OBJ) $(OWN_OBJ)

all: $(OUT)/gta2

$(OUT)/gta2: $(ALL_OBJ)
	$(CROSS)g++ $(LDFLAGS) -o $@ $(ALL_OBJ) $(LIBS)

$(OUT)/obj/game/%.o: $(CORE)/Source/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OUT)/obj/shim/%.o: src/shim/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OUT)/obj/own/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

# the rasteriser is the one hot spot: always -O2
$(OUT)/obj/own/rast.o: OPT = -O2

.PHONY: flags clean
flags:
	@echo '$(CXXFLAGS)'

clean:
	rm -rf $(OUT)/obj $(OUT)/gta2

-include $(ALL_OBJ:.o=.d)
