"""Overwrite the E16A bench application and verify its startup frame."""
import argparse
import socket
import struct
import time
import zlib
from pathlib import Path

import upload as u


def run(bus, image):
    # Exercise an incomplete word, a partial page and multiple erase rows.
    image += b'\x7e'
    print("Waiting for E16A. Reset the board now.", flush=True)
    if u.exchange(bus, 0, u.MAGIC, 50) != 57088:
        raise ValueError("expected a 64 KiB target")
    u.exchange(bus, u.MAGIC, len(image))
    for pos in range(0, len(image), 4):
        word = int.from_bytes(image[pos:pos + 4].ljust(4, b'\xff'), 'little')
        u.exchange(bus, u.APP + pos, word, 3)
    try:
        u.exchange(bus, 2, zlib.crc32(image) ^ 1)
    except u.DeviceError as error:
        if error.status != 3:
            raise
    else:
        raise ValueError("target accepted a bad CRC")
    print("Bad CRC rejected. Retrying with the correct image.", flush=True)
    u.upload(bus, image)
    deadline = time.monotonic() + 4
    while (remaining := deadline - time.monotonic()) > 0:
        bus.settimeout(remaining)
        ident, size, payload = u.FRAME.unpack(bus.recv(u.FRAME.size))
        if ident == 0x581 and size == 8 and payload == b'BOOT' + struct.pack('<I', u.APP):
            print("Probe started with VTOR at 0x2000.")
            return
    raise TimeoutError("missing probe startup frame")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('-i', '--interface', default='can0')
    args = parser.parse_args()
    try:
        with socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW) as bus:
            bus.bind((args.interface,))
            run(bus, Path('build/ATSAMC21E16A-pa22-probe.bin').read_bytes())
    except (ValueError, OSError) as error:
        parser.exit(1, f"Bench test failed. {error}\n")
