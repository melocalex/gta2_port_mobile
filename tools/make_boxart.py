#!/usr/bin/env python3
"""Generates package/boxart.png: plain text on a flat background, drawn with a built-in 5x7 font. Original artwork:
no game screenshots, no logos, nothing from the game. Usage: python3 tools/make_boxart.py package/boxart.png"""
import struct
import sys
import zlib

G = {
    'A': ".###.|#...#|#...#|#####|#...#|#...#|#...#", 'B': "####.|#...#|#...#|####.|#...#|#...#|####.",
    'C': ".###.|#...#|#....|#....|#....|#...#|.###.", 'D': "####.|#...#|#...#|#...#|#...#|#...#|####.",
    'E': "#####|#....|#....|####.|#....|#....|#####", 'F': "#####|#....|#....|####.|#....|#....|#....",
    'G': ".###.|#...#|#....|#.###|#...#|#...#|.###.", 'I': "#####|..#..|..#..|..#..|..#..|..#..|#####",
    'L': "#....|#....|#....|#....|#....|#....|#####", 'M': "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#",
    'N': "#...#|##..#|#.#.#|#..##|#...#|#...#|#...#", 'O': ".###.|#...#|#...#|#...#|#...#|#...#|.###.",
    'P': "####.|#...#|#...#|####.|#....|#....|#....", 'R': "####.|#...#|#...#|####.|#.#..|#..#.|#...#",
    'S': ".####|#....|#....|.###.|....#|....#|####.", 'T': "#####|..#..|..#..|..#..|..#..|..#..|..#..",
    'U': "#...#|#...#|#...#|#...#|#...#|#...#|.###.", 'W': "#...#|#...#|#...#|#.#.#|#.#.#|##.##|#...#",
    'X': "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#", 'Y': "#...#|#...#|.#.#.|..#..|..#..|..#..|..#..",
    '2': ".###.|#...#|....#|...#.|..#..|.#...|#####", ' ': ".....|.....|.....|.....|.....|.....|.....",
}
W, H = 400, 500
BG, FG, ACC = (24, 28, 40), (235, 235, 235), (230, 160, 40)
px = [[BG] * W for _ in range(H)]


def text(s, y, scale, color):
    width = len(s) * 6 * scale - scale
    x0 = (W - width) // 2
    for i, ch in enumerate(s):
        rows = G[ch].split('|')
        for ry, row in enumerate(rows):
            for rx, c in enumerate(row):
                if c == '#':
                    for dy in range(scale):
                        for dx in range(scale):
                            px[y + ry * scale + dy][x0 + (i * 6 + rx) * scale + dx] = color


for y in range(H):
    if y < 12 or y >= H - 12:
        px[y] = [ACC] * W
text("GTA2", 50, 14, FG)
text("PORT", 190, 10, ACC)
text("UNOFFICIAL", 300, 5, FG)
text("EXPERIMENTAL", 350, 5, FG)
text("BRING YOUR", 405, 4, FG)
text("OWN DATA", 440, 4, FG)

raw = b''.join(b'\x00' + bytes(v for p in row for v in p) for row in px)


def chunk(tag, data):
    return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xFFFFFFFF)


png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
open(sys.argv[1], 'wb').write(png)
print('wrote', sys.argv[1], len(png), 'bytes')
