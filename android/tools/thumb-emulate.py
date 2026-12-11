#!/usr/bin/env python3
"""Tiny Thumb register tracker for the prologue of a v7a function.

Resolves the `ldr rX,[pc,#imm]` + `add rX,pc` idiom that ARM32 compilers use for
vtable and string references, so a derived function address can be checked
against the class it really belongs to.

Only a handful of instructions are modelled; anything else is ignored. Values
that land in .rodata / .data.rel.ro are printed, because those are the
references that identify a function.

Usage: python3 thumb-emulate.py libnative_v7a.so 0x4e5814 [addr ...]
"""
import struct
import sys

import capstone

SO = sys.argv[1]
addrs = [int(x, 16) for x in sys.argv[2:]]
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


def sec_of(va):
    for s in secs:
        if s['addr'] and s['typ'] != 8 and s['addr'] <= va < s['addr'] + s['size']:
            return s['name']
    return None


def read_word(va):
    s = sec_of(va)
    if s is None:
        return None
    for sec in secs:
        if sec['name'] == s:
            o = sec['off'] + (va - sec['addr'])
            return struct.unpack_from('<I', d, o)[0]
    return None


def cstr(va, limit=96):
    if sec_of(va) not in ('.rodata', '.data.rel.ro', '.data'):
        return None
    for sec in secs:
        if sec['name'] == sec_of(va):
            o = sec['off'] + (va - sec['addr'])
            e = d.find(b'\x00', o, o + limit)
            if e < 0:
                return None
            return d[o:e].decode('latin-1', 'replace')
    return None


md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
md.detail = True


def reg(op):
    return op.reg


def func_end(va):
    """next .ARM.exidx start after va, i.e. a tight upper bound"""
    import bisect
    ex = [x for x in secs if x['name'] == '.ARM.exidx'][0]
    starts = []
    for i in range(ex['size'] // 8):
        w0, _ = struct.unpack_from('<II', d, ex['off'] + i * 8)
        starts.append((ex['addr'] + i * 8 + (w0 & 0x7fffffff)) & ~1)
    starts = sorted(set(starts))
    j = bisect.bisect_right(starts, va)
    return starts[j] if j < len(starts) else va + 0x400


def emulate(va, count=300):
    for sec in secs:
        if sec['name'] == '.text':
            off = sec['off'] + (va - sec['addr'])
    end = func_end(va)
    code = d[off:off + min(count * 4, max(8, end - va))]
    regs = {}
    out = []
    for ins in md.disasm(code, va):
        m, ops = ins.mnemonic, ins.operands
        if m == 'ldr' and len(ops) == 2 and ops[1].type == capstone.CS_OP_MEM \
                and ops[1].mem.base == capstone.arm.ARM_REG_PC:
            base = (ins.address + 4) & ~3
            w = read_word(base + ops[1].mem.disp)
            if w is not None:
                regs[ops[0].reg] = w
        elif m in ('add', 'adds') and len(ops) >= 2 \
                and ops[-1].type == capstone.CS_OP_REG \
                and ops[-1].reg == capstone.arm.ARM_REG_PC:
            dst = ops[0].reg
            cur = regs.get(dst, 0)
            regs[dst] = (cur + ins.address + 4) & 0xFFFFFFFF
        elif m == 'add' and len(ops) == 3 and ops[2].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = (regs.get(ops[1].reg, 0) + ops[2].imm) & 0xFFFFFFFF
        elif m in ('add', 'adds') and len(ops) == 2 \
                and ops[1].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = (regs.get(ops[0].reg, 0) + ops[1].imm) & 0xFFFFFFFF
        elif m == 'mov' and len(ops) == 2 and ops[1].type == capstone.CS_OP_REG:
            regs[ops[0].reg] = regs.get(ops[1].reg, 0)
        elif m == 'mov' and len(ops) == 2 and ops[1].type == capstone.CS_OP_IMM:
            regs[ops[0].reg] = ops[1].imm & 0xFFFFFFFF
        touched = [ops[0].reg] if ops and ops[0].type == capstone.CS_OP_REG else []
        for r in touched:
            v = regs.get(r)
            if v is None:
                continue
            s = sec_of(v)
            if s in ('.rodata', '.data.rel.ro', '.data'):
                t = cstr(v)
                out.append(f'  {ins.address:#08x} {m} {ins.op_str}  -> r{r} = {v:#x} ({s})'
                           + (f' "{t}"' if t else ''))
        if len(out) > 60:
            break
    return out


for va in addrs:
    print(f'== {va:#x}')
    for line in emulate(va):
        print(line)
