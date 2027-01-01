"""
Pack RGBA PNG frames into an LVGL 9 asset image (LV_COLOR_FORMAT_RGB565A8) for the "assets" partition.

RGB565A8 stores a plane of little-endian RGB565 pixels followed by a plane of 8-bit alpha,
which LVGL blends directly with no decoding at run time.

Usage:
    python png2lvgl.py NAME OUT_DIR ASSET_VERSION frame0.png frame1.png ...

Writes OUT_DIR/NAME_frames.bin: a 64-byte header, a table of frames, then the pixel data.
The build flashes it to the "assets" partition (partitions.csv), and the firmware memory-maps it,
so the frames stay out of the app image and the app is small enough for two OTA slots.

Header (little endian, 64 bytes):
    0  char[4]  magic "NKA1"
    4  u32      asset version (bumped whenever the frames change)
    8  u32      frame count
    12 u32      header + table size (offset of the first pixel)
    16 u32      total file size
    20 u32      CRC32 of everything after the header (table + pixels)
    24 ...      zero
Table: one 16-byte entry per frame: u16 w, u16 h, u32 offset (from file start), u32 size, u32 zero.
"""
import os
import struct
import sys
import zlib

import numpy as np
from PIL import Image

MAGIC = b"NKA1"
HEADER_SIZE = 64
ENTRY_SIZE = 16


def frame_bytes(path):
    img = np.asarray(Image.open(path).convert("RGBA"), dtype=np.uint16)
    r, g, b, a = img[..., 0], img[..., 1], img[..., 2], img[..., 3]
    rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    rgb565[a == 0] = 0  # keep fully transparent pixels clean
    h, w = a.shape
    return w, h, rgb565.astype("<u2").tobytes() + a.astype(np.uint8).tobytes()


def main():
    name, out_dir, version = sys.argv[1], sys.argv[2], int(sys.argv[3])
    paths = sys.argv[4:]
    frames = [frame_bytes(p) for p in paths]
    data_off = HEADER_SIZE + ENTRY_SIZE * len(frames)
    data_off = (data_off + 3) & ~3

    table = bytearray()
    pixels = bytearray()
    for w, h, data in frames:
        table += struct.pack("<HHIII", w, h, data_off + len(pixels), len(data), 0)
        pixels += data
    body = bytes(table) + bytes(data_off - HEADER_SIZE - len(table)) + bytes(pixels)
    total = HEADER_SIZE + len(body)
    header = struct.pack("<4sIIIII", MAGIC, version, len(frames), data_off, total, zlib.crc32(body))
    header += bytes(HEADER_SIZE - len(header))

    with open(os.path.join(out_dir, f"{name}_frames.bin"), "wb") as f:
        f.write(header + body)
    print(f"{len(frames)} frames, asset v{version}, {total} bytes -> {name}_frames.bin")


if __name__ == "__main__":
    main()
