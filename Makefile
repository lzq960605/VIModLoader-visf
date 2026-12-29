ifeq ($(PS5_PAYLOAD_SDK),)
$(error set PS5_PAYLOAD_SDK to your ps5-payload-sdk folder)
endif
BUILD := $(or $(TMPDIR),/tmp)

all:
	@[ -d ref/stb ] || { echo "run ./dependencies.sh first"; exit 1; }
	$(MAKE) -C payload vimodloader PS5_PAYLOAD_SDK="$(abspath $(PS5_PAYLOAD_SDK))" TMPDIR="$(BUILD)"
	@ls -l out/consola/vimodloader/*.elf

.PHONY: all
