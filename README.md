# SAM C21 CAN bootloader

Bare-metal XC32 firmware and a Linux Python 3.8+ uploader using the standard
library. Supports ATSAMC21 E/G/J 15A through 18A, J17AU/J18AU and N17A/N18A.
Use the binary for the exact part. The firmware uses the device pack for
peripheral definitions, flash size and SRAM limits.

## Build and install

Tested build tools are Microchip XC32 6.00 and SAMC21_DFP 3.9.248.
Override Make variables XC (full path ending in xc32) and PACK (directory
containing samc21 and samc21n) for other installation locations.

```sh
make PART=ATSAMC21E15A
make all
make test
```

Program the matching `build/<PART>.bin` at flash address zero using SWD.
Back up existing firmware and fuse settings first. The default make target
is ATSAMC21J18A. Reserve the first 8 KiB for the loader and the final 256-byte
row for the image record. After installing the loader, BOOTPROT value 0x2
protects the first 8 KiB (datasheet DS60001479N, section 27). Preserve
unrelated fuses. Use no main-flash EEPROM emulation, unlocked application
and metadata regions, and watchdog always-on disabled.

## TCAN334 boards

Run `make tcan334` for all five boards or `make J18A-PB16-PB17` for one.
Use the exact target from the table. Program `build/ATSAMC21<Target>-TCAN334.bin`
at address zero via SWD. The matching `-probe.bin` is a test application
for upload over CAN.

| Target | Controller | TX | RX | Outputs held low |
|---|---|---|---|---|
| E16A-PA19-PA22 | CAN0 | PA24 | PA25 | PA19, PA22 |
| E16A-PA22-PA23 | CAN0 | PA24 | PA25 | PA22, PA23 |
| G18A-PA20-PA25 | CAN0 | PB22 | PB23 | PA20, PA25 |
| J18A-PA12-PA28 | CAN0 | PA24 | PA25 | PA12, PA28 |
| J18A-PB16-PB17 | CAN1 | PB14 | PB15 | PB16, PB17 |

The G18A uses PB22 and PB23
because PA25 is required as a low output. The TCAN334 builds leave both
outputs low through application handoff. Preserve those settings in the
application. All use the same 500 kbit/s protocol and `upload.py`. The
Linux interface name is independent of the target CAN controller.

## Prepare the application

Set flash origin to 0x2000 and length as below in the application's linker
script. Keep the target's normal SRAM layout. Place the vector table first
and ensure startup keeps VTOR at 0x2000. Export a raw binary starting at
the vector table, excluding bootloader, configuration words and metadata.

| Density | Flash | Maximum binary bytes | SRAM |
|---|---:|---:|---:|
| 15 | 32 KiB | 24320 | 4 KiB |
| 16 | 64 KiB | 57088 | 8 KiB |
| 17 | 128 KiB | 122624 | 16 KiB |
| 18 | 256 KiB | 253696 | 32 KiB |

### Applications that write persistent settings

The loader checks the CRC of every uploaded byte at each boot. Keep writable
settings outside the binary and separate from the final metadata row.
For the E16A application supplied as `default.bin`, reserve the following
ranges in the application linker script.

| E16A address range | Use |
|---|---|
| `0x2000–0xFDFF` | Application, maximum 56,832 bytes (length `0xDE00`) |
| `0xFE00–0xFEFF` | Settings, one 256-byte row, excluded from the binary |
| `0xFF00–0xFFFF` | Bootloader metadata |

Point the application's settings read, erase and write routines at
`0xFE00`. Exclude the row from loadable data, for example with a separate
`NOLOAD` section. The generic E16A uploader still allows 57,088 bytes,
so enforce the smaller limit in the application build. A larger upload
or a chip erase can destroy saved settings.

For the specific 9,888-byte test image, `python3 relocate_default.py`
reproduces `default-e16a-fixed.bin` from the original `default.bin`.
It checks the input SHA-256 before changing the two settings pointers.
This workaround does not migrate existing settings. Back them up before
updating. For other builds make the change in the application source.

The loader restores the 4 MHz CPU clock, stops SysTick, disconnects the CAN
pins and puts the selected CAN controller in initialization mode before branching. Initialize all
application peripherals and clocks normally.

## Upload

Connect the pins listed above (generic builds use PA24 TX and PA25 RX) through an enabled
CAN transceiver to a terminated bus with a Linux CAN adapter. Generic builds leave PA22
untouched. For the E16A board with TCAN1044ADDFRQ1, use `make bench-board`
and flash `build/ATSAMC21E16A-pa22.bin`. This build drives PA22 low to
enable the transceiver and releases it before application startup. The
application must also drive PA22 low to use CAN. Use one target on an isolated,
trusted bus. IDs are fixed and the protocol has no authentication or
part identification. Check the binary is for the correct board.

```sh
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
python3 upload.py -i can0 application.bin
```

Reset the board when prompted. With a valid application the loader listens
for one second after verification. Otherwise it waits indefinitely. The
uploader polls for about ten seconds. Starting an update invalidates the
old application. There is no rollback. After interruption reset and resend
the full image. Successful verification triggers a reset.

## Wire protocol

Classical CAN, standard ID 0x700 request and 0x680 reply, DLC 8, two
little-endian uint32 fields. Wait for each reply before sending the next
request. Replies echo the first field and return zero on success except
for discovery. Status 2 indicates flash failure and 3 indicates CRC or
vector failure. Invalid or out-of-order requests get no reply.

| Operation | First field | Second field |
|---|---|---|
| Discover | 0 | 0x314E4143, reply gives capacity in bytes |
| Begin | 0x314E4143 | Exact image length |
| Data | Flash byte address, starting at 0x2000 | Four bytes, pad final word with FF |
| Finish | 2 | zlib CRC-32 of unpadded image |

The last acknowledged word can be repeated. The device erases rows as
needed, programs and reads back 64-byte pages, and checks the flashed
image before recording magic, length and CRC in the last row. It rechecks
these fields and vectors on every boot.

## Bench verification

`make test` uses simulated replies. To test the physical link on the E16A,
install the PA22 bootloader via SWD. Use an isolated bus with hardware
loopback off and both ends terminated. This bench test overwrites the
application twice. It deliberately sends an incorrect CRC first, retries
with the regular uploader, then waits for the application to report VTOR
on ID 0x581. The expected payload is `42 4F 4F 54 00 20 00 00`.

```sh
make bench-board
python3 bench.py -i can0
```

The loader's 500 kbit/s timing uses OSC48M divided by three and an 81.25%
sample point. Check oscillator accuracy over the intended voltage and
temperature range before deployment.

### E16A hardware results

The ATSAMC21E16A revision 5 board with PA22 controlling STB passed
discovery, bad CRC rejection, retry and application startup on can0 at
500 kbit/s. The CLI transferred a 57,088-byte probe padded to capacity in
23.8 seconds, then a 292-byte probe during the reset window. The final
probe reported VTOR 0x2000 on ID 0x581. Other variants have build coverage
only.
