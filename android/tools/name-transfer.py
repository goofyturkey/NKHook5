#!/usr/bin/env python3
"""Transfer arm64 function names onto the armeabi-v7a binary.

The v7a libnative.so is stripped, but it still contains the pretty-function
strings the arm64 symbol database was built from ("IFile
*CBaseFileIO::OpenFile(const std::string &, ...)",
"bool C_ZipArchive::Init(...)"). Any function that logs or asserts references
its own name, so scanning every function's literal pool for those strings
recovers an exact arm64 <-> v7a address pair without any interpolation.

Emit one line per match:
  v7a_addr  arm64_addr  name  string

Usage: python3 name-transfer.py libnative_v7a.so functions.csv
"""
import csv
import re
import struct
import sys

import capstone

SO, FUNC_CSV = sys.argv[1], sys.argv[2]
d = open(SO, 'rb').read()
assert d[:4] == b'\x7fELF' and d[4] == 1

(e_shoff,) = struct.unpack_from('<I', d, 0x20)
(e_shentsize, e_shnum, e_shstrndx) = struct.unpack_from('<HHH', d, 0x2e)
secs = []
for i in range(e_shnum):
    b = e_shoff + i * e_shentsize
    nm, typ, flags, addr, off, size, link, info, align, ent = struct.unpack_from(
        '<IIIIIIIIII', d, b)
    secs.append(dict(nm=nm, typ=typ, addr=addr, off=off, size=size))
_stro = secs[e_shstrndx]['off']


def sn(x):
    o = _stro + x
    e = d.index(b'\x00', o)
    return d[o:e].decode('latin-1')


for s in secs:
    s['name'] = sn(s['nm'])

text = [s for s in secs if s['name'] == '.text'][0]
rod = [s for s in secs if s['name'] == '.rodata'][0]
ex = [s for s in secs if s['name'] == '.ARM.exidx'][0]

starts = []
for i in range(ex['size'] // 8):
    w0, _ = struct.unpack_from('<II', d, ex['off'] + i * 8)
    starts.append((ex['addr'] + i * 8 + (w0 & 0x7fffffff)) & ~1)
starts = sorted(set(starts))


def word_at(va):
    for s in secs:
        if s['addr'] and s['typ'] != 8 and s['addr'] <= va < s['addr'] + s['size']:
            o = s['off'] + (va - s['addr'])
            return struct.unpack_from('<I', d, o)[0]
    return None


def rodata_str(va, limit=200):
    if not (rod['addr'] <= va < rod['addr'] + rod['size']):
        return None
    o = rod['off'] + (va - rod['addr'])
    e = d.find(b'\x00', o, o + limit)
    if e < 0:
        return None
    try:
        return d[o:e].decode('utf-8')
    except UnicodeDecodeError:
        return None


# arm64 name -> [addrs]
# the qualified name that introduces the parameter list, e.g.
# "virtual bool CBasePositionableObject::HitTest(CVec2, f32)"
#                        ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
TOKEN = re.compile(r'([A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+)\s*\(')
by_token = {}
for row in csv.DictReader(open(FUNC_CSV)):
    nm = row['name'].strip()
    if not nm or nm.endswith('vf') or '::vf' in nm:
        continue
    a = int(row['addr'], 16)
    for m in set(TOKEN.findall(nm)):
        # also allow the trailing Component::Method of a longer qualified name
        by_token.setdefault(m, set()).add(a)

md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
md.detail = True
PC = capstone.arm.ARM_REG_PC


def scan(fstart, fend):
    off = text['off'] + (fstart - text['addr'])
    code = d[off:off + (fend - fstart)]
    regs = {}
    seen = set()
    out = []
    for ins in md.disasm(code, fstart):
        m, ops = ins.mnemonic, ins.operands
        if m == 'ldr' and len(ops) == 2 and ops[1].type == capstone.CS_OP_MEM \
                and ops[1].mem.base == PC:
            w = word_at(((ins.address + 4) & ~3) + ops[1].mem.disp)
            if w is not None:
                regs[ops[0].reg] = w
        elif m in ('add', 'adds') and ops and ops[-1].type == capstone.CS_OP_REG \
                and ops[-1].reg == PC:
            r = ops[0].reg
            regs[r] = (regs.get(r, 0) + ins.address + 4) & 0xFFFFFFFF
        elif m == 'add' and len(ops) == 3 and ops[2].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = (regs.get(ops[1].reg, 0) + ops[2].imm) & 0xFFFFFFFF
        elif m in ('add', 'adds') and len(ops) == 2 and ops[1].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = (regs.get(ops[0].reg, 0) + ops[1].imm) & 0xFFFFFFFF
        elif m == 'mov' and len(ops) == 2 and ops[1].type == capstone.CS_OP_REG:
            regs[ops[0].reg] = regs.get(ops[1].reg, 0)
        elif m == 'mov' and len(ops) == 2 and ops[1].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = ops[1].imm & 0xFFFFFFFF
        for r, v in regs.items():
            if v in seen:
                continue
            s = rodata_str(v)
            if s and '::' in s:
                seen.add(v)
                out.append((v, s))
    return out


matches = []
for i, f in enumerate(starts):
    fend = starts[i + 1] if i + 1 < len(starts) else f + 0x400
    if fend - f > 0x8000:
        fend = f + 0x8000
    for va, s in scan(f, fend):
        toks = set(TOKEN.findall(s))
        hit = None
        for t in toks:
            if t in by_token:
                hit = t
                break
        if hit:
            matches.append((f, va, hit, sorted(by_token[hit]), s))

print(f'# {len(matches)} function/name matches', file=sys.stderr)
seen = set()
for f, va, tok, addrs, s in matches:
    key = (f, tok)
    if key in seen:
        continue
    seen.add(key)
    amb = ' AMBIG' if len(addrs) > 1 else ''
    print(f'{f:#x} {addrs[0]:#x}{amb} {tok}  | {s[:110]}')
