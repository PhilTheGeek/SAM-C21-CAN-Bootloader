XC ?= /opt/microchip/xc32/v6.00/bin/xc32
PACK ?= $(HOME)/.mchp_packs/Microchip/SAMC21_DFP/3.9.248
PART ?= ATSAMC21J18A
PARTS := $(foreach p,E G J,$(addprefix ATSAMC21$(p),15A 16A 17A 18A)) ATSAMC21N17A ATSAMC21N18A ATSAMC21J17AU ATSAMC21J18AU
DFP = $(PACK)/samc21$(if $(findstring C21N,$(PART)),n)
OUT = build/$(PART)
.PHONY: bench-board
bench-board:
	$(MAKE) PART=ATSAMC21E16A OUT=build/ATSAMC21E16A-pa22 BOARD_FLAGS=-DTCAN1044_PA22 firmware probe

.PHONY: firmware all test
firmware: $(OUT).bin
all:
	@set -e; for p in $(PARTS); do $(MAKE) --no-print-directory PART=$$p firmware; done
$(OUT).bin: boot.c can0.h boot.ld Makefile
	mkdir -p build
	$(XC)-gcc $(BOARD_FLAGS) -mprocessor=$(PART) -mdfp=$(DFP) -Os -Wall -Wextra -Werror -mno-device-startup-code -ffreestanding -nostdlib -Wl,-Tboot.ld,-Map=$(OUT).map boot.c -o $(OUT).elf
	$(XC)-objcopy -O binary -j .text $(OUT).elf $@
test:
	python3 -m unittest

.PHONY: probe
probe: $(OUT)-probe.bin
$(OUT)-probe.bin: probe.c can0.h boot.ld Makefile
	mkdir -p build
	$(XC)-gcc $(BOARD_FLAGS) -mprocessor=$(PART) -mdfp=$(DFP) -Os -Wall -Wextra -Werror -mno-device-startup-code -ffreestanding -nostdlib -Wl,--defsym=PROBE=1,-Tboot.ld probe.c -o $(OUT)-probe.elf
	$(XC)-objcopy -O binary -j .text $(OUT)-probe.elf $@
