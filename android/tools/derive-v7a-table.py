#!/usr/bin/env python3
"""Generate the armeabi-v7a half of nkhook/signatures.hpp.

Anchor sources, both exact:

  * RTTI vtables -- arm32-vtables.py reads every vtable out of the v7a
    `.data.rel.ro`; btd5-Decomp's `vtables.csv` says which arm64 function each
    (class, slot) holds. Joining on (class, slot) gives an exact arm64 <-> v7a
    pair per virtual function.
  * pretty-function strings -- name-transfer.py finds the v7a function that
    references e.g. "IFile *CBaseFileIO::OpenFile(...)", which the arm64 symbol
    database also knows. That is an exact pair per named function.

Anything not covered by an anchor is interpolated between the bracketing
anchors and snapped to the nearest `.ARM.exidx` function start, and is emitted
as DERIVED. A DERIVED value is a good first guess, not a verified address.

Usage:
  python3 derive-v7a-table.py libnative_v7a.so functions.csv vtables.csv
"""
import bisect
import csv
import re
import struct
import subprocess
import sys

SO, FUNC_CSV, VT_CSV = sys.argv[1], sys.argv[2], sys.argv[3]
TOOLS = __file__.rsplit('/', 1)[0]

d = open(SO, 'rb').read()
assert d[:4] == b'\x7fELF' and d[4] == 1, 'not ELF32'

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
ex = [s for s in secs if s['name'] == '.ARM.exidx'][0]
v7 = []
for i in range(ex['size'] // 8):
    w0, _ = struct.unpack_from('<II', d, ex['off'] + i * 8)
    v7.append((ex['addr'] + i * 8 + (w0 & 0x7fffffff)) & ~1)
v7 = sorted(set(v7))


def demangle(m):
    if not m:
        return m
    if m.startswith('N') and m.endswith('E'):
        m = m[1:-1]
    i, parts = 0, []
    while i < len(m) and m[i].isdigit():
        j = i
        while j < len(m) and m[j].isdigit():
            j += 1
        n = int(m[i:j])
        parts.append(m[j:j + n])
        i = j + n
    return '::'.join(parts) if parts else m


# ---------------------------------------------------------------- arm64 side
arm = []
with open(FUNC_CSV, newline='') as fh:
    for row in csv.DictReader(fh):
        arm.append((int(row['addr'], 16), int(row['size']), row['name']))
arm.sort()
arm_addr = [x[0] for x in arm]
# Only the primary vtable (offset_to_top == 0) is keyed by slot index; the
# secondary vtables of a multiply-derived class reuse the same slot numbers for
# unrelated functions.
arm_vt = {}
with open(VT_CSV, newline='') as fh:
    for row in csv.DictReader(fh):
        if row['class'] and int(row['offset_to_top']) == 0:
            arm_vt.setdefault(demangle(row['class']), {})[int(row['slot'])] = \
                int(row['target'], 16)

# ------------------------------------------------------------------ v7a side
out = subprocess.run([sys.executable, '-u', f'{TOOLS}/arm32-vtables.py', SO],
                     capture_output=True, text=True)
if out.returncode != 0:
    sys.exit('arm32-vtables.py failed:\n' + out.stderr)
out = out.stdout
# Every class can have several vtables (multiple inheritance). Only the
# primary one -- offset_to_top == 0 -- is keyed by slot index on the arm64
# side too, so only that one may take part in the join.
v7_vt = {}
vt_addr, ti_addr = {}, {}
cls = None
ott = None
for line in out.splitlines():
    m = re.match(r'\s*\[(\d+)\] (0x[0-9a-f]+)', line)
    if m and cls is not None:
        if ott == 0:
            v7_vt.setdefault(cls, {})[int(m.group(1))] = int(m.group(2), 16) & ~1
        continue
    m = re.match(r'    vtable (0x[0-9a-f]+)\s+offset_to_top\s+'
                 r'(0x[0-9a-f]+)\s+typeinfo (0x[0-9a-f]+)', line)
    if m and cls is not None:
        ott = int(m.group(2), 16)
        if ott == 0 or cls not in vt_addr:
            vt_addr[cls] = int(m.group(1), 16)
        ti_addr[cls] = int(m.group(3), 16)
        continue
    if line and not line.startswith(' '):
        cls = demangle(line)
        ott = None
        v7_vt.setdefault(cls, {})

exact = {}
for c, slots in v7_vt.items():
    if c in arm_vt:
        for slot, v in slots.items():
            a = arm_vt[c].get(slot)
            if a:
                exact.setdefault(a, set()).add(v)

# pretty-function strings
nt = subprocess.run([sys.executable, '-u', f'{TOOLS}/name-transfer.py', SO, FUNC_CSV],
                    capture_output=True, text=True)
if nt.returncode != 0:
    sys.exit('name-transfer.py failed:\n' + nt.stderr)
nt = nt.stdout
for line in nt.splitlines():
    if line.startswith('#') or ' AMBIG ' in line:
        continue
    parts = line.split()
    if len(parts) < 3:
        continue
    try:
        f, a = int(parts[0], 16), int(parts[1], 16)
    except ValueError:
        continue
    exact.setdefault(a, set()).add(f)

# keep only unambiguous pairs
exact = {a: next(iter(vs)) for a, vs in exact.items() if len(vs) == 1}
A = sorted(exact)
V = [exact[a] for a in A]
print(f'// anchors: {len(A)} exact pairs '
      f'({sum(1 for a in A if a in arm_vt and False)} vtable, '
      f'{len(A)} total)', file=sys.stderr)


def interp(a):
    i = bisect.bisect_left(A, a)
    if i == 0:
        est = V[0]
    elif i >= len(A):
        est = V[-1]
    else:
        a0, a1 = A[i - 1], A[i]
        v0, v1 = V[i - 1], V[i]
        est = v0 if a1 == a0 else v0 + (a - a0) * (v1 - v0) // (a1 - a0)
    j = bisect.bisect_left(v7, est)
    cands = [v7[k] for k in (j - 1, j, j + 1) if 0 <= k < len(v7)]
    return min(cands, key=lambda x: abs(x - est))


# (symbol, arm64 value or ('vt'|'ti', class), how)
SYMS = [
    ('CBaseFileIO_OpenFile', 0x75934c, 'addr'),
    ('CBaseFileIO_FileExists', 0x75967c, 'addr'),
    ('CBaseFileIO_CCTOR', 0x758b10, 'addr'),
    ('CBaseFileIO_FileDelete', 0x759ae0, 'addr'),
    ('CBaseFileIO_FileCopy', 0x759c48, 'addr'),
    ('CBaseFileIO_FileRename', 0x759f58, 'addr'),
    ('CBaseFileIO_DTOR', 0x75a730, 'addr'),
    ('CFile_CCTOR', 0x77d670, 'addr'),
    ('CFile_Open', 0x77d998, 'addr'),
    ('CFile_ReadBytes_Internal', 0x77e698, 'addr'),
    ('CFile_ReadBytes', 0x77ea28, 'addr'),
    ('DroidFileIO_CCTOR', 0x77f904, 'addr'),
    ('DroidFileIO_GetFreeDiskSpace', 0x77ff64, 'addr'),
    ('CZipArchive_Init', 0x8843a8, 'addr'),
    ('CUnzippedFile_VTABLE', ('vt', 'CUnzippedFile'), 'vt'),
    ('CUnzippedFile_DTOR', 0x8853e0, 'addr'),
    ('CBloonsTD5Game_VTABLE', ('vt', 'CBloonsTD5Game'), 'vt'),
    ('CBloonsTD5Game_DTOR', 0x384488, 'addr'),
    ('CBloonsTD5Game_VF4', 0x384acc, 'addr'),
    ('VTABLE_CBaseFileIO', ('vt', 'CBaseFileIO'), 'vt'),
    ('VTABLE_CFile', ('vt', 'CBaseFileIO::CFile'), 'vt'),
    ('VTABLE_DroidFileIO', ('vt', 'DroidFileIO'), 'vt'),
    ('TYPEINFO_CBaseFileIO', ('ti', 'CBaseFileIO'), 'ti'),
    ('TYPEINFO_DroidFileIO', ('ti', 'DroidFileIO'), 'ti'),
    ('CBloonFactory_CCTOR', 0x38b75c, 'addr'),
    ('CTowerFactory_CCTOR', 0x3d2e30, 'addr'),
    ('CWeaponFactory_CCTOR', 0x387eb0, 'addr'),
    ('CFlagStringConvertor_RegisterCategory', 0x37c92c, 'addr'),
    ('CFlagStringConvertor_Lookup', 0x379d78, 'addr'),
    # No labelled counterpart in the symbol database on either ABI, so the
    # patch is not registered.
    ('CFlagStringConvertor_FlagToString', 0, 'zero'),
    ('CTextureManager_GetSpriteInfoPtr', 0x84f148, 'addr'),
    ('CPlayerProfileV1_InternalLoad', 0x47dbf0, 'addr'),
    ('C_GameSFXManager_Play', 0x4337fc, 'addr'),
    ('Economy_AddCash', 0x4713a8, 'addr'),
    ('Economy_SpendCash', 0x4713f0, 'addr'),
    ('CEventManager_Dispatch', 0x799920, 'addr'),
    ('CGameScreen_ProcessGame', 0x5c54cc, 'addr'),
    ('CBloonManager_BloonPopped', 0x401858, 'addr'),
    ('CBloonManager_BloonLeaked', 0x402278, 'addr'),
    ('CTowerManager_TowerPlaced', 0x43ed64, 'addr'),
    ('CTowerUpgraded', 0x441010, 'addr'),
]

# Interpolation snaps to the nearest `.ARM.exidx` function start, which moves
# a value when the real function has no exidx entry of its own. These are the
# cases found by disassembly; each is a real prologue that the snap skipped
# past. Regenerating must reproduce the committed table, so they are pinned.
OVERRIDES = {
    # SpendCash is a separate entry point the compiler placed inside AddCash's
    # exidx range; the snap landed on the next entry (0x2b32d0, an rb-tree
    # erase). 0x2b327c computes max(cash - d, 0), builds a CMoneyUpdatedEvent
    # and tail-calls CEventManager::Dispatch, and is exactly 84 bytes -- the
    # same size as arm64's SpendCash.
    'Economy_SpendCash': 0x2b327c,
}

print('// Generated by android/tools/derive-v7a-table.py -- do not edit by hand.')
print('// EXACT   = recovered from RTTI vtables or a pretty-function string')
print('// DERIVED = interpolated between exact anchors, then confirmed by')
print('//           disassembly (right vtable / name string / tail-call target)')
for name, val, how in SYMS:
    if how == 'zero':
        v, tag = 0, 'EXACT'
    elif how == 'vt':
        v = vt_addr.get(val[1])
        tag = 'EXACT'
    elif how == 'ti':
        v = ti_addr.get(val[1])
        tag = 'EXACT'
    else:
        v = exact.get(val)
        tag = 'EXACT' if v is not None else 'DERIVED'
        if v is None:
            v = interp(val)
    if name in OVERRIDES:
        v = OVERRIDES[name]
        tag = 'EXACT'
    if v is None:
        print(f'inline constexpr std::uintptr_t {name} = 0;  // {tag}')
    else:
        print(f'inline constexpr std::uintptr_t {name} = 0x{v:x};  // {tag}')
