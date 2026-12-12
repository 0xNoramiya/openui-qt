# SPDX-License-Identifier: MIT
"""Write a raw Linux framebuffer dump as a PNG, using only the standard library.

    python3 fb2png.py DUMP OUT.png [/sys/class/graphics/fb0]

Reads the geometry from sysfs (virtual_size, bits_per_pixel, stride); 32 bpp is read as BGRX, the
layout of the framebuffers Qt's linuxfb writes to. Prints how many distinct colours the image has,
and exits 1 when it has fewer than 16: nothing was drawn (a cleared framebuffer with a stray cursor
or a few dim pixels has two or three; a rendered UI, hundreds).
"""
import pathlib
import struct
import sys
import zlib

MIN_COLOURS = 16


def main() -> int:
    dump, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    sysfs = pathlib.Path(sys.argv[3] if len(sys.argv) > 3 else "/sys/class/graphics/fb0")
    width, height = (int(v) for v in (sysfs / "virtual_size").read_text().strip().split(","))
    bpp = int((sysfs / "bits_per_pixel").read_text())
    stride = int((sysfs / "stride").read_text())
    if bpp != 32:
        print(f"{bpp} bits per pixel: only 32 is supported", file=sys.stderr)
        return 2
    data = dump.read_bytes()
    rows, colours = [], set()
    for y in range(height):
        line = data[y * stride : y * stride + width * 4]
        if len(line) < width * 4:
            break
        rgb = bytearray()
        for x in range(0, width * 4, 4):
            b, g, r = line[x], line[x + 1], line[x + 2]
            rgb += bytes((r, g, b))
            if len(colours) < 256:
                colours.add((r, g, b))
        rows.append(b"\0" + bytes(rgb))

    def chunk(kind: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, len(rows), 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 6))
    png += chunk(b"IEND", b"")
    out.write_bytes(png)
    print(f"{out}: {width}x{len(rows)}, {len(colours)}{'+' if len(colours) == 256 else ''} colours")
    return 0 if len(colours) >= MIN_COLOURS else 1


if __name__ == "__main__":
    sys.exit(main())
