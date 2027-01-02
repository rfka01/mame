#!/usr/bin/env python3
# Builds the ROM files of the v20mc and v30mc devices from the bit
# transcriptions of the NEC V20 die in https://github.com/dbalsom/x86_microcode
# (folder v20/):
#
#   vx0_microcode.bin   258 columns of the microcode ROM with 4 words of 29 bits
#                       each, as 32-bit little endian (first field in the top bits)
#   vx0_activation.bin  257 terms of the activation PLA, which selects a column:
#                       mask and match of the top 13 bits of the microaddress,
#                       16 bits little endian
#   vx0_group.bin       59 terms of the group decode PLA: mask and match of the
#                       opcode class and the opcode (10 bits), and 14 outputs, 16
#                       bits little endian
#
# The V20 and V30 have the same ROM; a metal option selects the column of the
# hardware interrupt sequence (119 on the V20, 120 on the V30).
#
# usage: vx0mc_rom.py <v20 folder> <output folder>

import os, struct, sys

src, dst = sys.argv[1], sys.argv[2]
def lines(n): return [l.rstrip() for l in open(os.path.join(src, n)) if l.strip()]
def term(s):
    return (int(''.join('0' if c == '?' else '1' for c in s), 2), int(s.replace('?', '0'), 2))

rom = lines("v20_microcode_01.txt")
assert len(rom) == 29 * 4 and all(len(l) == 258 for l in rom)
pla = lines("v20_activation_pla.txt")
assert len(pla) == 257 and all(len(l) == 13 for l in pla)
group = [l.split() for l in lines("v20_pla3.txt")]
assert len(group) == 59

os.makedirs(dst, exist_ok=True)
with open(os.path.join(dst, "vx0_microcode.bin"), "wb") as f:
    for col in range(258):
        for word in range(4):
            f.write(struct.pack("<I", int(''.join(rom[bit * 4 + 3 - word][col] for bit in range(29)), 2)))
with open(os.path.join(dst, "vx0_activation.bin"), "wb") as f:
    for t in pla:
        f.write(struct.pack("<HH", *term(t)))
with open(os.path.join(dst, "vx0_group.bin"), "wb") as f:
    for g in group:
        f.write(struct.pack("<HHH", *term(''.join(g[:-1])), int(g[-1], 2)))
print("ok")
