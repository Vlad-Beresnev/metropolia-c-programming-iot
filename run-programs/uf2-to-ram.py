#!/usr/bin/env python3
"""Convert a complete RP2040 RAM UF2 into a binary for OpenOCD."""
import struct
import sys
from pathlib import Path

START = 0x20000000
END = 0x20042000
FAMILY = 0xE48BFF56


def convert(src: Path, dest: Path) -> None:
    data = src.read_bytes()
    if not data or len(data) % 512:
        raise ValueError('Not a complete UF2 file')
    chunks = {}
    ranges = []
    count = None
    for offset in range(0, len(data), 512):
        block = data[offset:offset + 512]
        magic1, magic2, flags, address, length, number, total, family = struct.unpack_from('<8I', block)
        if (magic1, magic2, struct.unpack_from('<I', block, 508)[0]) != (0x0A324655, 0x9E5D5157, 0x0AB16F30):
            raise ValueError('Invalid UF2 block')
        if flags & 0x1 or not flags & 0x2000 or family != FAMILY:
            raise ValueError('Expected RP2040 firmware blocks')
        if not (0 < length <= 476 and START <= address and address + length <= END):
            raise ValueError('This is not a RAM firmware image')
        if not total or (count is not None and count != total) or number >= total or number in chunks:
            raise ValueError('Incomplete or duplicate UF2 blocks')
        count = total
        chunks[number] = (address, block[32:32 + length])
        ranges.append((address, address + length))
    if count != len(chunks) or set(chunks) != set(range(count)):
        raise ValueError('Missing UF2 blocks')
    ranges.sort()
    if ranges[0][0] != START or any(a[1] > b[0] for a, b in zip(ranges, ranges[1:])):
        raise ValueError('RAM image has a missing start or overlapping blocks')
    image = bytearray(ranges[-1][1] - START)
    for address, payload in chunks.values():
        image[address - START:address - START + len(payload)] = payload
    dest.write_bytes(image)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit('Usage: uf2-to-ram.py INPUT.uf2 OUTPUT.bin')
    try:
        convert(Path(sys.argv[1]), Path(sys.argv[2]))
    except (OSError, ValueError) as error:
        sys.exit(f'Cannot load firmware: {error}')
