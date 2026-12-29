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
firmware: $(OUT).bin $(OUT).hex
all:
	@set -e; for p in $(PARTS); do $(MAKE) --no-print-directory PART=$$p firmware; done
$(OUT).elf: boot.c can_bus.h board.h boot.ld Makefile
	mkdir -p build
	$(XC)-gcc $(BOARD_FLAGS) -mprocessor=$(PART) -mdfp=$(DFP) -Os -Wall -Wextra -Werror -mno-device-startup-code -ffreestanding -nostdlib -Wl,-Tboot.ld,-Map=$(OUT).map boot.c -o $@

$(OUT).bin $(OUT)-probe.bin: %.bin: %.elf
	$(XC)-objcopy -O binary -j .text $< $@

$(OUT).hex $(OUT)-probe.hex: %.hex: %.elf
	$(XC)-objcopy -O ihex -j .text $< $@

test:
	python3 -m unittest

.PHONY: probe
probe: $(OUT)-probe.bin $(OUT)-probe.hex
$(OUT)-probe.elf: probe.c can_bus.h board.h boot.ld Makefile
	mkdir -p build
	$(XC)-gcc $(BOARD_FLAGS) -mprocessor=$(PART) -mdfp=$(DFP) -Os -Wall -Wextra -Werror -mno-device-startup-code -ffreestanding -nostdlib -Wl,--defsym=PROBE=1,-Tboot.ld probe.c -o $@

# Each board gets its own ELF, map, binary and matching test application.
TCAN334_BOARDS = E16A-PA19-PA22 E16A-PA22-PA23 G18A-PA20-PA25 J18A-PA12-PA28 J18A-PB16-PB17
.PHONY: tcan334 $(TCAN334_BOARDS)
tcan334: $(TCAN334_BOARDS)
$(TCAN334_BOARDS): fields = $(subst -, ,$@)
$(TCAN334_BOARDS):
	$(MAKE) --no-print-directory PART=ATSAMC21$(word 1,$(fields)) \
	    OUT=build/ATSAMC21$@-TCAN334 \
	    BOARD_FLAGS=-DTCAN334_$(word 2,$(fields))_$(word 3,$(fields)) firmware probe
