"""Send a SAM C21 application binary over Linux SocketCAN."""
import argparse
import socket
import struct
import time
import zlib
from pathlib import Path

APP = 0x2000
MAGIC = 0x314E4143
REQUEST, RESPONSE = 0x700, 0x680
FRAME = struct.Struct("=IB3x8s")
WORDS = struct.Struct("<II")


class DeviceError(ValueError):
    def __init__(self, status):
        self.status = status
        reason = {2: "flash error", 3: "CRC or vector check failed"}
        super().__init__(reason.get(status, f"device error {status}"))


def exchange(bus, op, value, attempts=1):
    frame = FRAME.pack(REQUEST, 8, WORDS.pack(op, value))
    for _ in range(attempts):
        bus.settimeout(1)
        bus.send(frame)
        deadline = time.monotonic() + (0.2 if op == 0 else 2)
        while (remaining := deadline - time.monotonic()) > 0:
            bus.settimeout(remaining)
            try:
                ident, dlc, payload = FRAME.unpack(bus.recv(FRAME.size))
            except socket.timeout:
                break
            echo, status = WORDS.unpack(payload)
            if ident == RESPONSE and dlc == 8 and echo == op:
                if op and status:
                    raise DeviceError(status)
                return status
    raise TimeoutError(f"no reply for 0x{op:x}. Check wiring and reset the target")


def upload(bus, image):
    size = len(image)
    if not 10 <= size <= 256 * 1024 - APP - 256:
        raise ValueError("invalid binary size")
    sp, pc = WORDS.unpack_from(image)
    if not pc & 1 or not APP + 8 <= pc < APP + size:
        raise ValueError("invalid reset vector. Link the application at 0x2000")
    capacity = exchange(bus, 0, MAGIC, 50)
    if capacity + APP + 256 not in (32768, 65536, 131072, 262144):
        raise ValueError("unknown target capacity")
    if size > capacity:
        raise ValueError(f"image exceeds available {capacity} bytes")
    ram = (capacity + APP + 256) // 8
    if sp & 7 or not 0x20000000 < sp <= 0x20000000 + ram:
        raise ValueError("invalid initial stack pointer for target")
    exchange(bus, MAGIC, size)
    for pos in range(0, size, 4):
        word = int.from_bytes(image[pos:pos+4].ljust(4, b"\xff"), "little")
        exchange(bus, APP + pos, word, 3)
    exchange(bus, 2, zlib.crc32(image))


def configure_bus(bus, interface):
    # Match standard data frames only. CAN_ERR_FLAG selects error filters.
    mask = socket.CAN_SFF_MASK | socket.CAN_EFF_FLAG | socket.CAN_RTR_FLAG
    bus.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_FILTER,
                   struct.pack("=II", RESPONSE, mask))
    bus.bind((interface,))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("-i", "--interface", default="can0")
    args = parser.parse_args()
    try:
        image = args.binary.read_bytes()
        with socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW) as bus:
            configure_bus(bus, args.interface)
            print("Waiting for bootloader. Reset the target now.", flush=True)
            upload(bus, image)
        print(f"Verified {len(image)} bytes. Target restarting.")
    except (ValueError, OSError) as error:
        parser.exit(1, f"Upload failed. {error}\n")


if __name__ == "__main__":
    main()
