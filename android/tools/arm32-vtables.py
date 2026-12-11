#!/usr/bin/env python3
"""Dump the RTTI vtables of the armeabi-v7a `libnative.so`.

A vtable group in `.data.rel.ro` has the Itanium/ARM-EABI shape:

    [offset_to_top]  [typeinfo *]  [slot 0] [slot 1] ...

`typeinfo *` points at a `std::type_info`-shaped object whose second word is
the mangled class name in `.rodata`. Slots are absolute pointers into `.text`
(Thumb addresses, bit 0 set).

Cross-referencing the names against btd5-Decomp's
`btd5/symbols/android-4.8/vtables.csv` yields the 32-bit address of every
virtual function -- the arm64 entries in nkhook/signatures.hpp are useless for
a v7a build.

Usage:
  python3 arm32-vtables.py libnative.so                 # all vtables
  python3 arm32-vtables.py libnative.so CBaseFileIO ... # name filter (substring)
"""
import bisect
import struct
import sys

SO = sys.argv[1]
FILTER = sys.argv[2:]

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

_RANGES = sorted((s['addr'], s['off'] - s['addr'], s['size'])
                 for s in secs if s['typ'] != 8 and s['addr'])


def v2o(va):
    i = bisect.bisect_right(_RANGES, (va, float('inf'), 0)) - 1
    if i < 0:
        return None
    addr, delta, size = _RANGES[i]
    return addr + delta + (va - addr) if va < addr + size else None


def word(va):
    o = v2o(va)
    return None if o is None else struct.unpack_from('<I', d, o)[0]


def cstr(va):
    o = v2o(va)
    if o is None:
        return None
    e = d.index(b'\x00', o)
    return d[o:e].decode('latin-1')


text = SECMAP['.text']
ro = SECMAP['.rodata']
dr = SECMAP['.data.rel.ro']
TEXT_LO, TEXT_HI = text['addr'], text['addr'] + text['size']
RO_LO, RO_HI = ro['addr'], ro['addr'] + ro['size']
DR_LO, DR_HI = dr['addr'], dr['addr'] + dr['size']


def is_text_ptr(v):
    return isinstance(v, int) and TEXT_LO <= v < TEXT_HI


# --- walk .data.rel.ro for vtable-shaped groups ------------------------------
# Pure-virtual slots are null in this binary, so a run of text pointers can
# stop early. Rescan each candidate start and keep the longest plausible run.
found = []
va = DR_LO
while va < DR_HI - 8:
    if is_text_ptr(word(va)) and va - 8 >= DR_LO:
        ti = word(va - 4)
        name = None
        if isinstance(ti, int) and DR_LO <= ti < DR_HI:
            np = word(ti + 4)
            if isinstance(np, int) and RO_LO <= np < RO_HI:
                name = cstr(np)
        if name:
            slots = []
            p = va
            zeros = 0
            while p < DR_HI and zeros < 2:
                w = word(p)
                if is_text_ptr(w):
                    slots.append(w)
                    zeros = 0
                elif w == 0:
                    slots.append(0)
                    zeros += 1
                else:
                    break
                p += 4
            while slots and slots[-1] == 0:
                slots.pop()
            if len(slots) >= 2:
                found.append((va, word(va - 8), ti, name, slots))
            va = p
            continue
    va += 4

print(f'# {len(found)} vtables with a readable RTTI name', file=sys.stderr)

for va, otop, ti, name, slots in found:
    if FILTER and not any(f in name for f in FILTER):
        continue
    print(f'{name}')
    print(f'    vtable {va:#x}  offset_to_top {otop:#x}  typeinfo {ti:#x}')
    for i, s in enumerate(slots):
        print(f'      [{i}] {s:#x}')
