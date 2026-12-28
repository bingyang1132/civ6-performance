"""Check every address fact of Civ6Perf_Yields against the game DLLs on disk (read only).

Parses the four lists in src/YieldsTargets.h (YLD_PROLOGUES, YLD_SITES, YLD_RELS, YLD_LOCS) and checks:
  * every listed byte, rel32 operand and exported function;
  * FastStepInsert: 0x126780 is called only by the two TrackedValue::AddStep functions, both with mid = last - 1, and calls
    only the two swap functions; the String move constructor, instruction by instruction, copies each member from the same
    offset of the source (no address of either object is stored) and calls only SharedString's move constructor, which does
    the same; std::vector's own reallocation of the step type uses exactly that constructor;
  * FastFindUpdateChange: the body writes nothing but its stack and calls only EditPlayer, which is a pure load; its callers
    use only rax afterwards;
  * MergeYieldEvents: the four functions that send the city yield event ignore its result; every function that sends an event
    out of the game core passes Cache::Dispatcher::Send first; the cache handlers are only reached through that dispatcher;
  * FastResourceYields / FastEntertainmentAmenities: both functions and everything they reach, virtual calls included, write
    no memory but their stack; no absolute pointer to either exists; every caller uses only the returned integer;
  * with --plugin: the built plugin holds no local path or user name.
Exit code 0 = all checks passed.   Usage: python verify_targets.py [--game ROOT] [--plugin DLL]
"""
import argparse
import hashlib
import os
import re
import struct
import sys

import capstone
from capstone import x86

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src', 'YieldsTargets.h')
GAME = os.environ.get("CIV6_GAME_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI")
FAILS = []


class Image:
    def __init__(self, path):
        d = open(path, 'rb').read()
        self.sha = hashlib.sha256(d).hexdigest()
        e = struct.unpack_from('<I', d, 60)[0]
        n = struct.unpack_from('<H', d, e + 6)[0]
        o = e + 24 + struct.unpack_from('<H', d, e + 20)[0]
        self.secs = [struct.unpack_from('<8sIIIIIIHHI', d, o + 40 * i) for i in range(n)]
        m = bytearray(max(s[2] + max(s[1], s[3]) for s in self.secs))
        for s in self.secs:
            m[s[2]:s[2] + s[3]] = d[s[4]:s[4] + s[3]]
        self.m = bytes(m)
        self.exports = {}
        x = struct.unpack_from('<I', d, e + 24 + 112)[0]
        if x:
            nn, af, an, ao = struct.unpack_from('<IIII', self.m, x + 24)
            for i in range(nn):
                a = struct.unpack_from('<I', self.m, an + 4 * i)[0]
                name = self.m[a:self.m.index(0, a)].decode('latin1')
                self.exports[name] = struct.unpack_from('<I', self.m, af + 4 * struct.unpack_from('<H', self.m, ao + 2 * i)[0])[0]

    def branches_to(self, target):
        """(rva, opcode) of every direct call/jmp rel32 to target in executable sections."""
        out = []
        for s in self.secs:
            if s[9] & 0x20000000:
                for p in re.finditer(rb'[\xe8\xe9]', self.m[s[2]:s[2] + s[1]]):
                    a = s[2] + p.start()
                    if a + 5 + struct.unpack_from('<i', self.m, a + 1)[0] == target:
                        out.append((a, self.m[a]))
        return out


def rep(ok, what):
    print('%s  %s' % ('PASS' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


def entries(text, macro):
    body = re.search(r'#define %s\(\w\) \\\n((?:.*\\\n)*.*)' % macro, text).group(1)
    for line in body.split('\n'):
        yield re.sub(r'/\*.*?\*/', '', line).strip(' \\')


def tail_bytes(args):
    return bytes(int(x, 16) for x in re.findall(r'\b0x[0-9A-F]{2}\b', args))


# What the virtual calls reach, printed from the running GameCore (outside the game): map vtable +0x50, +0x58,
# +0x60 and plot vtable +0x30.
VIRTUAL = (0x52d10, 0x52e10, 0x52dc0, 0x5f090)


def closure(im, md, roots):
    """Follows every direct call and jump. Returns (functions, writes outside the stack, indirect calls)."""
    seen, todo, bad, ind = set(), list(roots), [], []
    while todo:
        f = todo.pop()
        if f in seen:
            continue
        seen.add(f)
        work, vis, rsp = [f], set(), {'rsp'}
        first = next(md.disasm(im.m[f:f + 16], f), None)
        if first and first.op_str == 'rax, rsp':          # mov rax, rsp: the frame is addressed through rax until it is overwritten
            rsp.add('rax')
        while work:
            a = work.pop()
            while a not in vis:
                i = next(md.disasm(im.m[a:a + 16], a), None)
                if i is None:
                    bad.append((f, a, 'undecodable'))
                    break
                vis.add(a)
                o, m = i.operands, i.mnemonic
                mem = o and o[0].type == x86.X86_OP_MEM
                if m not in ('cmp', 'test', 'push', 'call', 'jmp', 'nop', 'comiss', 'ucomiss', 'bt') and mem and i.reg_name(o[0].mem.base) not in rsp:
                    bad.append((f, a, m + ' ' + i.op_str))
                if (m == 'xchg' and any(x.type == x86.X86_OP_MEM for x in o)) or i.prefix[0] == 0xf0 or m.startswith(('rep', 'stos', 'movs')) and m[4:5] in ('b', 'w', 'd', 'q', ' '):
                    bad.append((f, a, m + ' ' + i.op_str))
                if m == 'call' or (a != f and any(i.reg_name(r) in ('rax', 'eax', 'ax', 'al') for r in i.regs_access()[1])):
                    rsp.discard('rax')
                if m in ('ret', 'int3'):
                    break
                if m in ('call', 'jmp'):
                    if o[0].type != x86.X86_OP_IMM:
                        ind.append((f, a, i.op_str))
                        if m == 'jmp':
                            break
                    elif m == 'call' or not f <= o[0].imm < f + 0x800:
                        todo.append(o[0].imm)
                        if m == 'jmp':
                            break
                    else:
                        work.append(o[0].imm)
                        break
                elif m[0] == 'j':
                    work.append(o[0].imm)
                a = i.address + i.size
    return seen, bad, ind


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', default=GAME)
    ap.add_argument('--plugin')
    a = ap.parse_args()
    text = open(SRC, encoding='utf8').read()
    gc = Image(a.game + '/DLC/Expansion2/Binaries/Win64/GameCore_XP2_FinalRelease.dll')
    loc = Image(a.game + '/Base/Binaries/Win64Steam/Localization_FinalRelease.dll')
    rep(gc.sha in text and loc.sha in text, 'both DLLs are the reference build (sha256)')
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    dis = lambda im, s, e: list(md.disasm(im.m[s:e], s))

    n = 0
    for line in entries(text, 'YLD_PROLOGUES'):
        i, rva, b = re.match(r'P\((\w+), ".*?", (0x[0-9a-f]+), (.*)\)$', line).groups()
        b = tail_bytes(b)
        rep(len(b) >= 11 and gc.m[int(rva, 16):int(rva, 16) + len(b)] == b, 'entry %-17s %s' % (i, rva))
        n += 1
    for line in entries(text, 'YLD_SITES'):
        i, rva, b = re.match(r'S\((\w+), (0x[0-9a-f]+), (.*)\)$', line).groups()
        b = tail_bytes(b)
        rep(b and gc.m[int(rva, 16):int(rva, 16) + len(b)] == b, 'bytes %-17s %s (%d)' % (i, rva, len(b)))
        n += 1
    for line in entries(text, 'YLD_RELS'):
        i, rva, off, ln, tgt = re.match(r'R\((\w+), (0x[0-9a-f]+), (\d+), (\d+), (0x[0-9a-f]+)\)$', line).groups()
        rva = int(rva, 16)
        rep(rva + int(ln) + struct.unpack_from('<i', gc.m, rva + int(off))[0] == int(tgt, 16), 'rel32 %-17s %#x -> %s' % (i, rva, tgt))
        n += 1
    for line in entries(text, 'YLD_LOCS'):
        i, name, rva, b = re.match(r'L\((\w+), "(.*?)", (0x[0-9a-f]+), (.*)\)$', line).groups()
        b = tail_bytes(b)
        rep(loc.exports.get(name) == int(rva, 16) and loc.m[int(rva, 16):int(rva, 16) + len(b)] == b, 'Localization export %-10s %s (%d bytes)' % (i, rva, len(b)))
        n += 1
    rep(n == 70, '%d list entries parsed (expected 70)' % n)

    print('\n-- FastStepInsert --')
    rep(gc.branches_to(0x126780) == [(0x12fbf6, 0xe9), (0x27a609, 0xe8)], 'rotate is reached only from the two AddStep functions')
    rep(struct.pack('<Q', 0x180126780) not in gc.m, 'rotate has no absolute pointer to it (never called indirectly)')
    for s, e in ((0x12fbb9, 0x12fbf6), (0x27a5ca, 0x27a609)):
        t = ['%s %s' % (i.mnemonic, i.op_str) for i in dis(gc, s, e)]
        rep('mov r8, qword ptr [rdi + 8]' in t and 'lea rdx, [r8 - 0xb8]' in t, 'caller %#x: last = vector end, mid = last - 1 element' % s)
    calls = {int(i.op_str, 16) for i in dis(gc, 0x126780, 0x1268ae) if i.mnemonic == 'call'}
    rep(calls == {0x126d10, 0x140b10}, 'rotate calls only the two swaps')
    # String(String&&) and SharedString(SharedString&&): symbolic pass over straight-line code
    for name, s, e in (('String', 0xbcc0, 0xbd6c), ('SharedString', 0x9e30, 0x9e5d)):
        dst, src = {'rcx': 0}, {'rdx': 0}       # registers holding destination / source object + offset
        val, moved, bad = {}, {}, []
        r64 = lambda r: {'eax': 'rax', 'ecx': 'rcx', 'edx': 'rdx'}.get(r, r)
        for i in dis(loc, s, e):
            o = i.operands
            if i.mnemonic in ('push', 'pop', 'ret', 'int3', 'sub') or (i.mnemonic == 'add' and i.reg_name(o[0].reg) == 'rsp'):
                continue
            if i.mnemonic == 'call':
                if int(i.op_str, 16) != 0x9e30 or dst.get('rcx') != src.get('rdx'):
                    bad.append(i)
                else:
                    for k, w in ((0, 8), (8, 8), (16, 4), (20, 4), (24, 4)):
                        moved[dst['rcx'] + k] = w
                continue
            if i.mnemonic == 'xor':
                val[r64(i.reg_name(o[0].reg))] = 0
                continue
            if i.mnemonic == 'add':
                for t in (dst, src):
                    if i.reg_name(o[0].reg) in t:
                        t[i.reg_name(o[0].reg)] += o[1].imm
                continue
            if i.mnemonic == 'lea' and i.reg_name(o[1].mem.base) == 'rip':
                val['rax'] = 'vftable'
                continue
            if o[0].type == x86.X86_OP_REG:       # load, register copy or lea
                d = r64(i.reg_name(o[0].reg))
                new = [None, None, None]
                if o[1].type == x86.X86_OP_REG:
                    r = r64(i.reg_name(o[1].reg))
                    new = [dst.get(r), src.get(r), val.get(r)]
                else:
                    r = i.reg_name(o[1].mem.base)
                    if i.mnemonic == 'lea':
                        new = [dst[r] + o[1].mem.disp if r in dst else None, src[r] + o[1].mem.disp if r in src else None, None]
                    elif r in src:
                        new[2] = ('src', src[r] + o[1].mem.disp)
                for t, v in zip((dst, src, val), new):
                    t.pop(d, None)
                    if v is not None:
                        t[d] = v
                continue
            r, v = i.reg_name(o[0].mem.base), val.get(r64(i.reg_name(o[1].reg)))
            if r == 'rsp':
                continue
            if r in dst:
                off = dst[r] + o[0].mem.disp
                if v == ('src', off):
                    moved[off] = o[0].size
                elif not (v == 0 or (v == 'vftable' and off == 0)):
                    bad.append(i)
            elif not (r in src and v == 0):
                bad.append(i)
        want = {0: 8, 8: 8, 16: 4, 20: 4, 24: 4}
        if name == 'String':
            want = {**{8 + k: w for k, w in want.items()}, **{0x28 + k: w for k, w in want.items()}, **{k: 8 for k in range(0x48, 0x80, 8)}}
        rep(not bad and moved == want, '%s move constructor: every member copied unchanged from the same offset, nothing else stored' % name)
    imp = lambda i: i.address + i.size + i.operands[0].mem.disp
    t = dis(gc, 0x127b20, 0x127c30)
    slots = {imp(i) for i in t if i.mnemonic == 'call' and 'rip' in i.op_str}
    first = next(i for i in dis(gc, 0x140b37, 0x140b3d))
    rep(slots == {imp(first)}, 'vector reallocation (0x135ea0 -> 0x127b20) moves the String with the same imported move constructor')
    rep((0x135eeb, 0xe8) in gc.branches_to(0x127b20), 'vector reallocation calls 0x127b20 for every element')

    print('\n-- FastFindUpdateChange --')
    rep(gc.branches_to(0x10aa90) == [(0x109de5, 0xe8), (0x109e1f, 0xe8), (0x10c200, 0xe8)], 'three callers')
    ins = dis(gc, 0x10aa90, 0x10ab3f)
    rep([int(i.op_str, 16) for i in ins if i.mnemonic == 'call'] == [0x44f00], 'calls only EditPlayer')
    writes = [i for i in ins + dis(gc, 0x44f00, 0x44f0e) + dis(gc, 0x63d100, 0x63d113)
              if i.mnemonic in ('mov', 'add', 'or') and i.operands[0].type == x86.X86_OP_MEM and i.reg_name(i.operands[0].mem.base) != 'rsp']
    rep(not writes, 'it, EditPlayer and GetPlayer write no memory but the stack')
    vol = {'rcx', 'rdx', 'r8', 'r9', 'r10', 'r11'}
    full = lambda r: {'ecx': 'rcx', 'edx': 'rdx', 'r8d': 'r8', 'r9d': 'r9', 'r10d': 'r10', 'r11d': 'r11'}.get(r, r)
    for c in (0x109de5, 0x109e1f, 0x10c200):
        written, bad = set(), None
        for i in dis(gc, c + 5, c + 0x40):
            rd, wr = i.regs_access()
            if any(full(i.reg_name(r)) in vol - written for r in rd) or 'xmm' in i.op_str:
                bad = i
                break
            written |= {full(i.reg_name(r)) for r in wr}
            if i.mnemonic.startswith(('j', 'ret')):
                break
        rep(bad is None, 'caller %#x uses only rax after the call' % c)

    print('\n-- MergeYieldEvents --')
    key = struct.pack('<I', 0xef1e2348)
    code = gc.secs[0]
    at = [m.start() for m in re.finditer(re.escape(b'\xc7\x44\x24' ), gc.m[:code[2] + code[1]]) if gc.m[m.start() + 4:m.start() + 8] == key]
    rep(len(at) == 4, 'four functions send the city yield event %s' % [hex(x) for x in at])
    for s in at:
        after, sent = [], False
        for i in dis(gc, s, s + 0x60):
            if sent:
                after.append(i)
                if i.mnemonic == 'ret':
                    break
            sent = sent or (i.mnemonic == 'call' and i.op_str == '0x5fb8c0')
        used = [i for i in after if any(i.reg_name(r) in ('rax', 'eax', 'al') for r in i.regs_access()[0])]
        rep(sent and after and after[-1].mnemonic == 'ret' and not used, 'sender %#x does not use the result' % s)
    starts = sorted(struct.unpack_from('<I', gc.m, x)[0] for sec in gc.secs if sec[0].startswith(b'.pdata') for x in range(sec[2], sec[2] + sec[1], 12))
    disp = sorted(x for x, _ in gc.branches_to(0x7c670))
    outs = []
    for m in re.finditer(rb'\xff[\x50-\x57\x90-\x97]\xa0\x00\x00\x00', gc.m[:code[2] + code[1]]):
        c = m.start()
        w = gc.m[c - 0x30:c]
        if any(c - 0x30 + k + 7 + struct.unpack_from('<i', w, k + 3)[0] == 0xb8aa80 for k in range(len(w) - 7) if w[k:k + 2] == b'\x48\x8b' and w[k + 2] & 0xc7 == 5):
            outs.append(c)
    rep(len(outs) >= 28 and all(any(0 < c - x < 0x30 for x in disp) for c in outs), 'all %d places that send an event out call the dispatcher right before' % len(outs))
    rep(not any(gc.branches_to(h) for h in (0x72770, 0xc0da0, 0xc6e90, 0xb42e0, 0xc4b40)), 'the five cache handlers have no direct caller')

    print('\n-- FastResourceYields, FastEntertainmentAmenities --')
    fns, bad, ind = closure(gc, md, [0x14c5f0, 0x1239a0])
    rep(not bad, 'the two functions and the %d they reach by direct calls write only their stack %s' % (len(fns) - 2, bad))
    rep(len(ind) == 5, 'five virtual calls: %s' % ', '.join('%#x %s' % (x[1], x[2]) for x in ind))
    fns, bad, ind = closure(gc, md, VIRTUAL)
    rep(not bad and not ind, 'their targets (%s) write only their stack %s' % (', '.join('%#x' % v for v in VIRTUAL), bad + ind))
    for f, want in ((0x14c5f0, [0x1305cf]), (0x1239a0, [0x74169, 0x1238d6, 0x6cc349])):
        got = [x for x, _ in gc.branches_to(f)]
        rep(sorted(got) == sorted(want), '%#x is called only from %s' % (f, ', '.join(map(hex, got))))
        rep(struct.pack('<Q', 0x180000000 + f) not in gc.m, '%#x has no absolute pointer to it' % f)
        for c in got:
            written, badi, used = set(), None, False
            for i in dis(gc, c + 5, c + 0x30):
                rd, wr = i.regs_access()
                if any(full(i.reg_name(r)) in vol - written for r in rd) and i.mnemonic != 'xorps':
                    badi = i
                    break
                used = used or any(i.reg_name(r) == 'eax' for r in rd)
                written |= {full(i.reg_name(r)) for r in wr}
                if used:
                    break
            rep(used and badi is None, 'caller %#x uses only eax after the call' % c)

    if a.plugin:
        print('\n-- plugin binary --')
        b = open(a.plugin, 'rb').read()
        low = b.lower() + b.replace(b'\0', b'').lower()
        hits = [w for w in (os.environ.get('USERNAME', '').lower().encode() or b'?', b'\\users\\', b'.pdb', b'autociv\\', b'autociv/', b'@gmail', b'.cpp', b'hookapi.h') if w in low]
        hits += re.findall(rb'[A-Za-z]:[\\/][\w .-]{3}', b) + re.findall(rb'[A-Za-z]\0:\0[\\/]\0(?:[\w .-]\0){3}', b)   # a drive path, ASCII or UTF-16
        rep(not hits, 'no user name, local path, source or PDB name %s' % hits)
        print('sha256 ' + hashlib.sha256(b).hexdigest())
    print('\n%s' % ('FAILED %d' % len(FAILS) if FAILS else 'ALL PASS'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
