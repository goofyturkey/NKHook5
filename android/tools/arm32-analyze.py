#!/usr/bin/env python3
"""Static analysis for the armeabi-v7a `libnative.so` (ELF32, ARM mode).

Recovers every function's entry point from `.ARM.exidx` (the ARM exception
index, which the NDK emits for a C++ library) and then finds which functions
reference a given string. The game's asserts and logs embed
`__PRETTY_FUNCTION__`-style literals, so this names functions without
disassembling the whole image.

Used to derive the armeabi-v7a half of `nkhook/signatures.hpp` -- see
ANDROID_PORT.md 7.7.

Usage:
  python3 arm32-analyze.py libnative.so            # summary
  python3 arm32-analyze.py libnative.so SUB [..]   # xref specific substrings
"""
import bisect
import struct
import sys

SO = sys.argv[1]
WANTED = sys.argv[2:]

d = open(SO, 'rb').read()
assert d[:4] == b'\x7fELF' and d[4] == 1, "not ELF32"

(e_shoff,) = struct.unpack_from('<I', d, 0x20)
(e_shentsize, e_shnum, e_shstrndx) = struct.unpack_from('<HHH', d, 0x2e)
secs = []
for i in range(e_shnum):
    b = e_shoff + i * e_shentsize
    nm, typ, flags, addr, off, size, link, info, align, ent = struct.unpack_from(
        '<IIIIIIIIII', d, b)
    secs.append(dict(nm=nm, typ=typ, addr=addr, off=off, size=size))
_stro = secs[e_shstrndx]['off']


def secname(x):
    o = _stro + x
    e = d.index(b'\x00', o)
    return d[o:e].decode('latin-1')


for s in secs:
    s['name'] = secname(s['nm'])
SECMAP = {s['name']: s for s in secs}


def v2o(va):
    for s in secs:
        if s['typ'] != 8 and s['addr'] and s['addr'] <= va < s['addr'] + s['size']:
            return s['off'] + (va - s['addr'])
    return None


def cstr(va):
    o = v2o(va)
    if o is None:
        return None
    e = d.index(b'\x00', o)
    return d[o:e].decode('latin-1')


# --- function entry points from .ARM.exidx -----------------------------------
# Each entry is (word0, word1); word0's low 31 bits are the byte offset from
# the entry to the function it describes.
ex = SECMAP['.ARM.exidx']
NF = ex['size'] // 8
starts = []
for i in range(NF):
    w0, _ = struct.unpack_from('<II', d, ex['off'] + i * 8)
    starts.append(ex['addr'] + i * 8 + (w0 & 0x7fffffff))
starts.sort()
S_STARTS = starts


def func_of(va):
    i = bisect.bisect_right(S_STARTS, va) - 1
    return None if i < 0 else S_STARTS[i]


def func_size(start):
    i = bisect.bisect_right(S_STARTS, start)
    return None if i >= len(S_STARTS) else S_STARTS[i] - start


# --- locate wanted strings ---------------------------------------------------
# Linkers merge identical suffixes, so a wanted literal is often the tail of a
# longer string. Code references the *containing* string's start, so walk back
# to the previous NUL.
ro = SECMAP['.rodata']
NEEDLES = {}
for w in WANTED:
    needle = w.encode()
    i = d.find(needle, ro['off'], ro['off'] + ro['size'])
    while i != -1:
        start = d.rfind(b'\x00', 0, i) + 1
        NEEDLES[start - ro['off'] + ro['addr']] = w
        i = d.find(needle, i + 1, ro['off'] + ro['size'])

# --- scan .text for address materialisation ----------------------------------
# Raw encoding scan; ~6 MB of code in well under a second.
#   MOVW rd, #imm16 : cond=0xE, bits[27:20]=0x30
#   MOVT rd, #imm16 : cond=0xE, bits[27:20]=0x34
#   LDR  rd, [pc,#imm12] : 0xE59F0000 | rd<<12 | imm12
txt = SECMAP['.text']
base_va = txt['addr']
base_off = txt['off']
words = struct.unpack_from(f'<{txt["size"] // 4}I', d, base_off)

hits = {}
movw = {}


def record(target, at):
    if target in NEEDLES:
        hits.setdefault(target, []).append(at)


def imm16(w):
    """Thumb-style 12-bit + 4-bit immediate encoding shared by MOVW/MOVT."""
    return ((w >> 4) & 0xF000) | (w & 0xFFF)


for j, w in enumerate(words):
    at = base_va + j * 4
    if w & 0x0FF00000 == 0x03000000 and w & 0xF0000000 == 0xE0000000:
        rd = (w >> 12) & 0xF
        movw[rd] = imm16(w)
    elif w & 0x0FF00000 == 0x03400000 and w & 0xF0000000 == 0xE0000000:
        rd = (w >> 12) & 0xF
        lo = movw.pop(rd, None)
        if lo is not None:
            record((imm16(w) << 16) | lo, at)
    elif w & 0xFFFF0000 == 0xE59F0000:
        # LDR rd, [pc, #+/-imm12]; PC reads as instruction address + 8 in ARM
        # mode, and bit 23 (U) selects add vs subtract.
        imm = w & 0xFFF
        record((at + 8 - imm) if (w & (1 << 23)) == 0 else (at + 8 + imm), at)

# --- report ------------------------------------------------------------------
for target in sorted(NEEDLES):
    print(f'"{NEEDLES[target]}" @ {target:#x}  ({cstr(target)[:60]!r})')
    for at in hits.get(target, []):
        f = func_of(at)
        print(f"    ref {at:#x}  func {f:#x} size {func_size(f)}")

if not WANTED:
    print(f"# {len(S_STARTS)} function starts; first {S_STARTS[0]:#x}, "
          f"last {S_STARTS[-1]:#x}")
