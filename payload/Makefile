PS5_PAYLOAD_SDK ?= $(abspath ../../ps5-payload-sdk)
export LLVM_CONFIG ?= $(shell brew --prefix llvm@18 2>/dev/null || echo /usr/lib/llvm-18)/bin/llvm-config
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

GAME_DIR := $(shell python3 ../tools/juego.py dir)
ifeq ($(GAME_DIR),)
$(error no se con que version del juego trabajar)
endif

VIMOD := VImodloader-beta-0.35.elf
VIMOD_TMP := $(or $(TMPDIR),/tmp)/vimodloader
VIMOD_HOST ?= $(VIMOD_TMP)/capas.bin
VERSIONS := $(shell python3 ../tools/juego.py lista)
RULES := 2185056011
VIMOD_CXX := prepare.cpp $(wildcard convert/*.cpp)
MANAGE_CXX := $(wildcard manage/*.cpp)
PAGE_FLAGS := -DSCREEN_PAGE='"screen/page.html"' -DSCREEN_FONT='"screen/fonts/GajrajOne-Regular.ttf"'
VIMOD_FLAGS := -Wall -Wextra -O2 -I$(GAME_DIR)/.. -ffile-prefix-map=$(abspath ..)/=
vimodloader:
	mkdir -p $(VIMOD_TMP)
	for v in $(VERSIONS); do MOVER=1 TMPDIR=$(VIMOD_TMP) VP_GAME=$$v DLL_MOD=- PORT=dll sh ./build_blob.sh && cp $(VIMOD_TMP)/viceport-blob/host.bin $(VIMOD_TMP)/capa-$$v.bin || exit 1; done
	cat $(foreach v,$(VERSIONS),$(VIMOD_TMP)/capa-$(v).bin) > $(VIMOD_HOST)
	@echo "lleva: $(VERSIONS)"
	$(MAKE) $(VIMOD_TMP)/$(VIMOD)
	mkdir -p ../out/consola/vimodloader && cp $(VIMOD_TMP)/$(VIMOD) ../out/consola/vimodloader/$(VIMOD)
$(VIMOD_TMP)/$(VIMOD): FORCE
	mkdir -p $(VIMOD_TMP)/obj && rm -f $(VIMOD_TMP)/obj/*.o
	cd $(VIMOD_TMP)/obj && $(CXX) $(VIMOD_FLAGS) -std=c++17 -DCONVERT_RULES=$(RULES)u -c $(abspath $(VIMOD_CXX))
	cd $(VIMOD_TMP)/obj && $(CXX) $(VIMOD_FLAGS) -std=c++17 -c $(abspath $(MANAGE_CXX))
	$(CC) $(VIMOD_FLAGS) -c manage/rules.c -o $(VIMOD_TMP)/obj/rules.o
	$(CC) $(VIMOD_FLAGS) -DVP_HOST_BIN='"$(VIMOD_HOST)"' -c vimodloader.c -o $(VIMOD_TMP)/obj/vimodloader.o
	$(CC) -DVP_HOST_BIN='"$(VIMOD_HOST)"' -DVP_TILE='"../assets/logo/icono.png"' -c embed.S -o $(VIMOD_TMP)/obj/embed.o
	$(CC) $(VIMOD_FLAGS) -DSCREEN_PAGE='"screen/page.html"' -c screen/screen.c -o $(VIMOD_TMP)/obj/screen.o
	$(CC) $(PAGE_FLAGS) -c screen/page.S -o $(VIMOD_TMP)/obj/page.o
	$(CXX) -o $@ $(VIMOD_TMP)/obj/*.o -lSceSystemService -lSceUserService
FORCE:
vimod-elf: $(VIMOD_TMP)/$(VIMOD)

.PHONY: vimodloader vimod-elf FORCE

