#!/usr/bin/env python3
# Builds the ROM files of the i8088mc device from the bit transcriptions of the
# 8088 die by reenigne (8086_microcode_v2.zip, folder roms/):
#
#   i8088_microcode.bin  512 words of the microcode ROM, 21 bits each, as
#                        32-bit little endian (bit order as transcribed)
#   i8088_decoder.bin    128 terms of the microcode address decoder (stage 1),
#                        22 bits each (2 bits per input: 1 = needs 1, 2 = needs 0),
#                        32-bit little endian
#   i8088_trans.bin      33 rows of the translation ROM: mask, match, 14-bit
#                        target (16 bit little endian)
#   i8088_group.bin      38 columns of the group decode PLA: the 18 rows of its
#                        input plane and the 15 rows of its output plane, as two
#                        32-bit little endian words
#
# usage: i8088mc_rom.py <roms folder> <output folder>

import os, struct, sys

src, dst = sys.argv[1], sys.argv[2]
def lines(n): return open(os.path.join(src, n)).read().splitlines()

# microcode ROM
words = [0]*512
for y in range(4):
    h = 24 if y < 3 else 12
    for half in range(2):
        L = lines(("l" if half else "r") + str(y) + ".txt")
        for yy in range(h):
            ib = y*24 + yy
            for xx in range(64):
                if L[yy][63-xx] == '0':
                    words[xx*8 + half*4 + yy % 4] |= 1 << (20 - (ib >> 2))

# address decoder, stage 1
terms = [0]*128
xs = [0, 8, 24, 40, 56, 72, 88, 104, 120]
for g in range(9):
    n = 8 if g in (0, 8) else 16
    for h in range(2):
        L = lines(str(g) + ("t" if h == 0 else "b") + ".txt")
        for y in range(11):
            for x in range(n):
                if L[y][x] == '0':
                    terms[127 - (x + xs[g])] |= 1 << (y*2 + (h ^ (1 if y <= 2 else 0)))

# translation ROM
ts = open(os.path.join(src, "translation_8088.txt")).read()
rows = []
p = 0; c = ts[0]
for i in range(33):
    mask = bits = out = 0
    for j in range(8):
        if c != '?': mask |= 128 >> j
        if c == '1': bits |= 128 >> j
        p += 1; c = ts[p]
    for j in range(14):
        while c not in '01':
            p += 1; c = ts[p]
        if c == '1': out |= 8192 >> j
        p += 1; c = ts[p]
    while c not in '\r\n':
        p += 1; c = ts[p]
    while c in '\r\n':
        p += 1; c = ts[p]
    rows.append((mask, bits, out))

# group decode PLA
G = lines("group.txt")
cols = []
for x in range(38):
    inp = 0
    for y in range(18):
        ch = G[(y // 2) + 15][x]
        on = (ch in '*0') if (y & 1) == 0 else (ch in '*1')
        if on: inp |= 1 << y
    out = 0
    for y in range(15):
        if G[y][x] != '0': out |= 1 << y
    cols.append((inp, out))

os.makedirs(dst, exist_ok=True)
with open(os.path.join(dst, "i8088_microcode.bin"), "wb") as f:
    for w in words: f.write(struct.pack("<I", w))
with open(os.path.join(dst, "i8088_decoder.bin"), "wb") as f:
    for t in terms: f.write(struct.pack("<I", t))
with open(os.path.join(dst, "i8088_trans.bin"), "wb") as f:
    for m, b, o in rows: f.write(struct.pack("<BBH", m, b, o))
with open(os.path.join(dst, "i8088_group.bin"), "wb") as f:
    for i, o in cols: f.write(struct.pack("<II", i, o))
print("ok")
