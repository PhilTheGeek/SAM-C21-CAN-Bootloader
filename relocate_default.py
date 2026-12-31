"""Relocate the settings row for the specific E16A default.bin from 0x2000."""
from hashlib import sha256
from pathlib import Path
from struct import pack_into, unpack_from

SOURCE_SHA256 = "aeccf193e3dd8a7ba7cf1487a1fec08611fb7a76fe3aa2f281b65e0eec5f3528"


def relocate(image):
    if sha256(image).hexdigest() != SOURCE_SHA256:
        raise ValueError("Unknown application build. Relocate the settings in the application source.")
    result = bytearray(image)
    # Literal addresses used by the row erase/page write and settings read.
    for address in (0x34F0, 0x36DC):
        offset = address - 0x2000
        if unpack_from("<I", image, offset)[0] != 0x2B00:
            raise ValueError("Unexpected settings address")
        pack_into("<I", result, offset, 0xFE00)
    return result


if __name__ == "__main__":
    Path("default-e16a-fixed.bin").write_bytes(relocate(Path("default.bin").read_bytes()))
