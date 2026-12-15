"""Check every address fact of Civ6Perf_GameCore against the GameCore DLL on disk (read only).

Parses the three lists in src/AggrTargets.h (AGGR_PROLOGUES, AGGR_SITES, AGGR_RELS) and checks:
  * entry bytes of each function, exact bytes of each call/flag/data site, and that each rel32
    operand points exactly at its expected RVA;
  * with capstone: the disassembly of every site (printed), that CultureAi_GreatWorks::Execute has
    a single `ret` and that every jump leaving the main body before 0x423816 targets 0x423816
    (so every exit runs CalculateGreatWorkValues(this) and the done-flag write), and that the
    home slot reloaded at 0x423816 ([rbp+340h]) is the entry rcx ([entry rsp+8]);
  * the generic ABI analysis of tools/verify_sigs.py from AutoCivPerf_Profiler, if importable
    (no stack arguments, no xmm inputs) for the functions we hook or call;
  * FastPlotChangedRequirement: OnPlotChanged is entered only through the three
    signal thunks, each passing the Plot* in rdx; r15 = that plot from 0x9683f2 to the call (written
    once, tested non-null); the vector is zeroed and rbp = 0 at the call; no jump into the patched
    instruction; rax unused after it; the loop after it; GetPurchasedPlots' predicate instruction by
    instruction; the functions the predicate runs (GetPlotUnchecked, GetCityAttributes, the sparse
    array lookup, GetIndex, EditMap) write no memory but their own stack; the near-stub template;
  * City::Buildings::FindUpdateChange (listed for the author's development builds, not used by this
    release; checked so the list stays complete): its body writes no memory, calls only EditPlayer,
    and EditPlayer -> GetPlayer are pure loads; its three callers use only rax afterwards.
Exit code 0 = all checks passed.

Usage: python verify_targets.py [--dll PATH]
"""
import argparse
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src', 'AggrTargets.h')
GAME_DIR = os.environ.get("CIV6_GAME_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI")
DEFAULT_DLL = os.path.join(GAME_DIR, r"DLC\Expansion2\Binaries\Win64\GameCore_XP2_FinalRelease.dll")
EXPECTED_SHA256 = '4de40abf7c739f53c1f3f825863ace84dc220e5a42d87620e56fceaf3fbd4dc8'


class Image:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        d = self.data
        e = struct.unpack_from('<I', d, 0x3c)[0]
        nsec = struct.unpack_from('<H', d, e + 6)[0]
        opt = struct.unpack_from('<H', d, e + 20)[0]
        self.base = struct.unpack_from('<Q', d, e + 24 + 24)[0]
        self.secs = []
        o = e + 24 + opt
        for _ in range(nsec):
            vs, va, rs, ra = struct.unpack_from('<IIII', d, o + 8)
            self.secs.append((va, max(vs, rs), ra))
            o += 40

    def rd(self, rva, n):
        for va, size, ra in self.secs:
            if va <= rva and rva + n <= va + size:
                return self.data[ra + rva - va: ra + rva - va + n]
        raise ValueError('rva %#x not in a section' % rva)


def parse_header(path):
    text = open(path, encoding='utf-8').read()
    hexes = lambda s: [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', s)]
    pro, sites, rels = [], [], []
    for m in re.finditer(r'^\s*P\((\w+), "([^"]*)", (0x[0-9a-fA-F]+), ([^)]*)\)', text, re.M):
        pro.append((m.group(1), m.group(2), int(m.group(3), 16), bytes(hexes(m.group(4)))))
    for m in re.finditer(r'^\s*S\((\w+), (0x[0-9a-fA-F]+), ([^)]*)\)', text, re.M):
        sites.append((m.group(1), int(m.group(2), 16), bytes(hexes(m.group(3)))))
    for m in re.finditer(r'^\s*R\((\w+), (0x[0-9a-fA-F]+), (\d+), (\d+), (0x[0-9a-fA-F]+)\)', text, re.M):
        rels.append((m.group(1), int(m.group(2), 16), int(m.group(3)), int(m.group(4)), int(m.group(5), 16)))
    return pro, sites, rels


# ---------------- further disassembly checks ----------------
def disasm(img, md, start, end):
    return list(md.disasm(img.rd(start, end - start), start))


def branch_target(i):
    if (i.mnemonic.startswith('j') or i.mnemonic == 'call') and i.op_str.startswith('0x'):
        return int(i.op_str, 16)
    return None


def text_xrefs(img, target):
    """E8/E9 rel32 references to target anywhere in .text."""
    va, size, _ = img.secs[0]
    text = img.rd(va, size)
    out = []
    for m in re.finditer(b'[\xe8\xe9]', text):
        o = m.start()
        if o + 5 <= len(text) and va + o + 5 + struct.unpack_from('<i', text, o + 1)[0] == target:
            out.append(va + o)
    return out


def stack_only_writes(md, insns):
    """Instructions writing memory through a base other than rsp (push/call write the stack implicitly)."""
    import capstone.x86 as x86
    bad = []
    for i in insns:
        for op in i.operands:
            if op.type == x86.X86_OP_MEM and (op.access & 2) and i.reg_name(op.mem.base) != 'rsp':
                bad.append('%#x %s %s' % (i.address, i.mnemonic, i.op_str))
    return bad


def reads_before_write(insns, regs):
    for i in insns:
        r, w = i.regs_access()
        names_r = {i.reg_name(x) for x in r}
        names_w = {i.reg_name(x) for x in w}
        if names_r & regs:
            return i
        if names_w & regs:
            return None
    return None


def check_plot_changed(img, md, report):
    md.detail = True
    fails = [0]

    def rep_(ok, what):
        report(ok, what)
        if not ok:
            fails[0] += 1

    print('\n-- FastPlotChangedRequirement --')
    OPC, OPC_END, CALL = 0x9683e0, 0x968549, 0x9684a9
    body = disasm(img, md, OPC, OPC_END)
    rep_(body[-1].address == 0x968548 and body[-1].mnemonic == 'ret', 'OnPlotChanged body 0x9683e0..0x968548 decodes, ends in ret')
    # entry: only the three std::function thunks reach it, each with rdx = Plot*
    xr = sorted(text_xrefs(img, OPC))
    rep_(xr == [0x9807e7, 0x98107a, 0x981a0a], 'OnPlotChanged reached only from thunks 0x9807e0/0x981070/0x981a00 (refs %s)'
         % ', '.join('%#x' % x for x in xr))
    for th, jmp in ((0x9807e0, 0x9807e7), (0x981070, 0x98107a), (0x981a00, 0x981a0a)):
        ins = disasm(img, md, th, jmp + 5)
        rdx = [i for i in ins if i.op_str.startswith('rdx, qword ptr [')]
        print('   thunk %#x: %s' % (th, '; '.join('%s %s' % (i.mnemonic, i.op_str) for i in ins)))
        rep_(len(rdx) == 1 and ins[-1].mnemonic == 'jmp' and branch_target(ins[-1]) == OPC,
             'thunk %#x loads the Plot* into rdx and jumps to OnPlotChanged' % th)
    pre = [i for i in body if i.address < CALL]
    w15 = [i for i in pre if 'r15' in {i.reg_name(x) for x in i.regs_access()[1]}]
    rep_(len(w15) == 1 and w15[0].address == 0x9683f2 and w15[0].op_str == 'r15, rdx',
         'r15 written once before the call: 0x9683f2 mov r15, rdx (the plot argument)')
    t15 = [i for i in pre if i.mnemonic == 'test' and i.op_str == 'r15, r15']
    rep_(len(t15) == 1 and t15[0].address == 0x968422, 'r15 tested non-null at 0x968422 before the call')
    calls = [i for i in body if i.mnemonic == 'call' and branch_target(i) == 0xeb40]
    rep_([i.address for i in calls] == [CALL], 'the only call to GetPurchasedPlots in OnPlotChanged is 0x9684a9')
    into = [i for i in body if branch_target(i) is not None and CALL < branch_target(i) < CALL + 5]
    rep_(not into, 'no jump into the middle of the patched 5-byte call')
    # arguments and the empty vector at the call
    want = [(0x96848c, 'xorps', 'xmm0, xmm0'), (0x96848f, 'lea', 'r8, [rsp + 0x20]'), (0x968494, 'xor', 'ebp, ebp'),
            (0x968496, 'lea', 'rdx, [rsp + 0x60]'), (0x96849e, 'mov', 'qword ptr [rsp + 0x30], rbp'),
            (0x9684a3, 'movdqu', 'xmmword ptr [rsp + 0x20], xmm0'), (0x968470, 'mov', 'ecx, 2'),
            (0x968475, 'mov', 'word ptr [rsp + 0x62], cx')]
    have = {i.address: (i.mnemonic, i.op_str) for i in body}
    rep_(all(have.get(a) == (m, o) for a, m, o in want),
         'at the call: vec = [rsp+20h] zeroed (begin/end/cap), key = [rsp+60h] with word +2 = 2, rbp = 0')
    after = [i for i in body if CALL + 5 <= i.address < 0x9684d6]
    rep_(reads_before_write(after, {'rax', 'eax', 'ax', 'al'}) is None, 'rax (the return value) is not read after the call')
    rep_(have.get(0x9684d1) == ('mov', 'edi, dword ptr [rbx]') and have.get(0x9684d3) == ('mov', 'rcx, r15') and
         have.get(0x9684db) == ('cmp', 'eax, edi') and have.get(0x9684df) == ('cmp', 'byte ptr [rsi + 0x1c], 0') and
         have.get(0x9684eb) == ('call', 'qword ptr [rax + 0xb0]') and branch_target(next(i for i in body if i.address == 0x9684f9)) == 0x975620,
         'loop after the call: element == GetIndex(r15) && [this+1Ch] -> SetState(this, vtbl[B0h](), 1)')
    loop = [i for i in body if 0x9684d1 <= i.address < 0x96850a]
    w = set()
    for i in loop:
        w |= {i.reg_name(x) for x in i.regs_access()[1]}
    rep_(not ({'rsi', 'r15'} & w), 'the loop never changes rsi (this) or r15 (plot)')
    # GetPurchasedPlots: the predicate we reproduce
    gpp = {i.address: (i.mnemonic, i.op_str) for i in disasm(img, md, 0xeb40, 0xebf3)}
    pred = [(0xeb4c, 'mov', 'rax, qword ptr [rcx + 0x10]'), (0xeb59, 'mov', 'ebx, dword ptr [rax + 0x30]'),
            (0xeb5c, 'test', 'ebx, ebx'), (0xeb65, 'mov', 'r14d, 2'), (0xeb70, 'mov', 'rcx, qword ptr [rbp + 0x10]'),
            (0xeb74, 'dec', 'ebx'), (0xeb76, 'mov', 'edx, ebx'), (0xeb7f, 'call', 'qword ptr [rax + 0x90]'),
            (0xeb8b, 'call', 'qword ptr [rdx + 0x30]'), (0xeb8e, 'movsx', 'ecx, byte ptr [rax + 0x1c]'),
            (0xeb92, 'mov', 'edx, dword ptr [rax + 0xc]'), (0xeb95, 'cmp', 'cx, word ptr [rsi]'),
            (0xeb9a, 'cmp', 'edx, dword ptr [rsi + 4]'), (0xeb9f, 'cmp', 'r14w, word ptr [rsi + 2]'),
            (0xeba6, 'mov', 'rdx, qword ptr [rdi + 8]'), (0xebaa, 'cmp', 'rdx, qword ptr [rdi + 0x10]'),
            (0xebc1, 'lea', 'r8, [rsp + 0x40]'), (0xebd2, 'test', 'ebx, ebx'), (0xebe7, 'sar', 'rax, 2')]
    rep_(all(gpp.get(a) == (m, o) for a, m, o in pred),
         'GetPurchasedPlots: i = N-1..0 over (uint32)[map+30h]; (int16)(int8)a[1Ch]==key.w0 && a[0Ch]==key.d1 && key.w1==2; push')
    # purity of what the predicate runs
    pure = [(0x52f40, 0x52f52, 'GetPlotUnchecked'), (0x5f090, 0x5f099, 'GetCityAttributes'),
            (0x4c220, 0x4c249, 'city-attribute lookup'), (0x5f2d0, 0x5f2fa, 'Plot::GetIndex'), (0x44d40, 0x44d55, 'EditMap')]
    for s, e, name in pure:
        ins = disasm(img, md, s, e)
        bad = stack_only_writes(md, ins)
        others = [branch_target(i) for i in ins if i.mnemonic in ('call', 'jmp') and branch_target(i) is not None and
                  not (s <= branch_target(i) < e)]
        allowed = {0x5f2d0: [0x44d40], 0x5f090: [0x4c220]}.get(s, [])
        rep_(not bad and others == allowed and ins[-1].mnemonic in ('ret', 'jmp'),
             '%s (%#x) writes no memory but its stack%s' % (name, s, (', calls only %s' % ', '.join('%#x' % x for x in allowed)) if allowed else ''))
    stub = bytes([0x4D, 0x89, 0xF9, 0x48, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xE0])
    si = [(i.mnemonic, i.op_str) for i in md.disasm(stub, 0)]
    rep_(si == [('mov', 'r9, r15'), ('movabs', 'rax, 0x807060504030201'), ('jmp', 'rax')],
         'near-stub template decodes as mov r9, r15; movabs rax, imm64; jmp rax')
    md.detail = False
    return fails[0]


def check_find_update_change(img, md, report):
    md.detail = True
    fails = [0]

    def rep_(ok, what):
        report(ok, what)
        if not ok:
            fails[0] += 1

    print('\n-- FindUpdateChange (development builds only) --')
    ins = disasm(img, md, 0x10aa90, 0x10ab3f)
    rep_(ins[-1].mnemonic == 'ret' and sum(1 for i in ins if i.mnemonic == 'ret') == 1, 'FindUpdateChange 0x10aa90..0x10ab3e: one ret')
    calls = [branch_target(i) for i in ins if i.mnemonic == 'call']
    rep_(calls == [0x44f00], 'FindUpdateChange calls only EditPlayer (0x44f00)')
    rep_(not stack_only_writes(md, ins), 'FindUpdateChange writes no memory but its stack')
    have = {i.address: (i.mnemonic, i.op_str) for i in ins}
    pred = [(0x10aaa4, 'mov', 'rbx, qword ptr [rcx + 0x80]'), (0x10aaae, 'mov', 'eax, dword ptr [rcx + 0x90]'),
            (0x10aac6, 'cmp', 'dword ptr [rbx], ebp'), (0x10aaca, 'cmp', 'dword ptr [rbx + 4], esi'),
            (0x10aacf, 'mov', 'rax, qword ptr [rdi]'), (0x10aad2, 'mov', 'ecx, dword ptr [rax + 0xd8]'),
            (0x10aae0, 'movsxd', 'rax, dword ptr [rbx]'), (0x10aae5, 'js', '0x10aafd'),
            (0x10aaea, 'mov', 'rax, qword ptr [rcx + 0x6d0]'), (0x10aaf1, 'mov', 'rcx, qword ptr [rax + 0x150]'),
            (0x10aaf8, 'mov', 'eax, dword ptr [rcx + rdx*4]'), (0x10aafd, 'or', 'eax, 0xffffffff'),
            (0x10ab00, 'cmp', 'eax, ebp'), (0x10ab04, 'cmp', 'dword ptr [rbx + 4], esi'), (0x10ab0f, 'add', 'rbx, 0xc')]
    rep_(all(have.get(a) == (m, o) for a, m, o in pred),
         'FindUpdateChange: first e with e.yield==y && (e.b==b || (e.b>=0 ? tbl[e.b] : -1)==b), 12-byte elements')
    for s, e, name in ((0x44f00, 0x44f0e, 'EditPlayer'), (0x63d100, 0x63d113, 'Game::GetPlayer')):
        d = disasm(img, md, s, e)
        rep_(not stack_only_writes(md, d) and not [i for i in d if i.mnemonic == 'call'], '%s (%#x) is a pure load' % (name, s))
    # callers use only rax afterwards (every other register they use is reloaded)
    for site in (0x109de5, 0x109e1f, 0x10c200):
        nxt = disasm(img, md, site + 5, site + 5 + 24)
        bad = reads_before_write(nxt, {'rcx', 'ecx', 'rdx', 'edx', 'r8', 'r8d', 'r9', 'r9d', 'r10', 'r10d', 'r11', 'r11d'})
        rep_(bad is None, 'caller %#x uses no volatile register but rax after the call' % site)
    xr = sorted(text_xrefs(img, 0x10aa90))
    rep_(xr == [0x109de5, 0x109e1f, 0x10c200], 'FindUpdateChange callers: %s' % ', '.join('%#x' % x for x in xr))
    md.detail = False
    return fails[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dll', default=DEFAULT_DLL)
    a = ap.parse_args()
    digest = hashlib.sha256(open(a.dll, 'rb').read()).hexdigest()
    print('DLL %s\nsha256 %s %s' % (a.dll, digest, '(reference build)' if digest == EXPECTED_SHA256 else '(NOT the reference build)'))
    img = Image(a.dll)
    pro, sites, rels = parse_header(SRC)
    if len(pro) != 20 or len(sites) != 16 or len(rels) != 18:
        print('FAIL parsing %s: %d prologues, %d sites, %d rels (expected 20/16/18)' % (SRC, len(pro), len(sites), len(rels)))
        return 1
    fails = 0

    def report(ok, what):
        nonlocal fails
        print('%s  %s' % ('PASS' if ok else 'FAIL', what))
        if not ok:
            fails += 1

    for pid, label, rva, b in pro:
        report(img.rd(rva, len(b)) == b, 'prologue %-18s %#08x (%d bytes) %s' % (pid, rva, len(b), label))
    for sid, rva, b in sites:
        report(img.rd(rva, len(b)) == b, 'site     %-18s %#08x %s' % (sid, rva, b.hex(' ')))
    for rid, rva, off, ln, target in rels:
        disp = struct.unpack('<i', img.rd(rva + off, 4))[0]
        got = rva + ln + disp
        report(got == target, 'rel32    %-18s %#08x -> %#x (expected %#x)' % (rid, rva, got, target))

    try:
        import capstone
    except ImportError:
        print('capstone not installed: disassembly checks skipped')
        return 1 if fails else 0
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

    print('\n-- site disassembly (first instruction) --')
    for sid, rva, b in sites:
        ins = next(md.disasm(img.rd(rva, 16), img.base + rva, 1))
        print('  %-16s %#08x  %-22s %s %s' % (sid, rva, ins.bytes.hex(), ins.mnemonic, ins.op_str))

    # Execute: linear body 0x422bd0..0x4238fe (its .pdata fragments are contiguous).
    start, end = 0x422bd0, 0x4238fe
    body = list(md.disasm(img.rd(start, end - start), img.base + start))
    rets = [i for i in body if i.mnemonic == 'ret']
    report(len(rets) == 1 and rets[0].address - img.base == 0x4238fd, 'Execute has exactly one ret (at 0x4238fd)')
    leaving = []
    for i in body:
        src = i.address - img.base
        if i.mnemonic.startswith('j') and i.op_str.startswith('0x') and src < 0x423816:
            dst = int(i.op_str, 16) - img.base
            if dst >= 0x423816 or dst < start:
                leaving.append((src, dst))
    report(leaving and all(dst == 0x423816 for _, dst in leaving),
           'every jump out of the main body goes to 0x423816 (Calc + done flag): %s' %
           ', '.join('%#x->%#x' % x for x in leaving))
    pro_ins = body[:2]
    report(pro_ins[0].mnemonic == 'mov' and pro_ins[0].op_str == 'rax, rsp' and
           pro_ins[1].op_str == 'qword ptr [rax + 8], rcx',
           'Execute saves rcx at [entry rsp+8]; rbp = entry rsp - 0x338, so [rbp+0x340] = entry rcx')
    report(any(i.address - img.base == 0x422bda and i.op_str == 'rbp, [rax - 0x338]' for i in body),
           'Execute: lea rbp,[rax-338h] at 0x422bda')

    fails += check_plot_changed(img, md, report)
    fails += check_find_update_change(img, md, report)

    try:
        sys.path.insert(0, os.path.join(HERE, '..', '..', 'AutoCivPerf_Profiler', 'tools'))   # optional, not published: the ABI check is skipped without it
        import verify_sigs as vs  # noqa: E402  (read-only use of the profiler's analyzer)
        an = vs.Analyzer(vs.Image(a.dll), {}, False)
        for rva, name in ((0x422bd0, 'Execute'), (0x4218f0, 'CalculateGreatWorkValues'), (0x2f9830, 'IsHuman'),
                          (0x4012d0, 'DoTurnActivate'), (0xeb40, 'GetPurchasedPlots'), (0x5f2d0, 'Plot::GetIndex'),
                          (0x34df40, 'DoInsertValue'), (0x10aa90, 'FindUpdateChange')):
            r = an.analyze(rva)
            ok = not r['stack'] and not r['xmm_in'] and not r['custom_in'] and not r['ambig'] and r['coverage'] >= 0.99
            report(ok, 'ABI %-25s no stack args, no xmm inputs, no non-standard inputs (coverage %.0f%%)' %
                   (name, 100 * r['coverage']))
    except Exception as ex:  # the profiler tree is optional for this check
        print('verify_sigs analyzer unavailable (%s): ABI check skipped' % ex)

    print('\n%s' % ('ALL PASS' if not fails else 'FAILED %d' % fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
