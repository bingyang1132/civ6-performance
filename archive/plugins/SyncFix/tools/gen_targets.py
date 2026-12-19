"""Civ6Perf_SyncFix: verify the address facts against both game executables on disk (read only) and
write src/SyncFixTargets.h.

What it checks (exit code 0 = all passed, header written; otherwise nothing is written):
  * sha256 of CivilizationVI_DX12.exe and CivilizationVI.exe (DX11) are the builds analysed in
    the author's analysis notes;
  * every verified range lies in one section and contains no base relocation (so the bytes in
    memory equal the bytes on disk and a hash of them is meaningful);
  * DX11 and DX12: the instruction streams of every function range are identical after replacing
    rip-relative / call / jmp targets by placeholders, internal jumps have the same offsets, and
    the external targets map onto each other exactly as listed in PAIRS (so the plugin's logic is
    the same for both, only the RVAs differ);
  * the FGameSyncManager vtable slot 0 / slot 1 hold Register / Unregister, the constructor writes
    that vtable and the table layout constants the plugin depends on;
  * the facts the plugin reproduces, instruction by instruction (see FACTS below): the bucket index
    is (uint32)key % nBuckets at every hashing site, nodes are 0x18 bytes {key, value, next}, the
    insert order in DoInsertKey is GetRehashRequired -> alloc(0x18) -> copy pair -> next = 0 ->
    [rehash] -> link at the head -> ++count, erase unlinks / frees 0x18 / --count, the vanilla
    Register fast path (id != 0, found with same archive or absent) and Unregister fast path.
Then FNV-1a 64 of each range is written into the header, per executable.

Usage: python -I gen_targets.py [--game DIR] [--check]   (--check: verify only, do not write)
"""
import argparse
import hashlib
import os
import re
import struct
import sys

try:
    import capstone
except ImportError:  # pragma: no cover
    print("capstone is required (pip install capstone)")
    sys.exit(2)

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "src", "SyncFixTargets.h")
GAME = os.path.join(os.environ.get("CIV6_GAME_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI"),
                    r"Base\Binaries\Win64Steam")

SHA = {
    "dx12": "9d5c0ce047493126a3b0606cabc7f8b03e203c19cf107588784647005045bc39",
    "dx11": "080928a2820d341f4dfaa07877d7b11a6a1a007752c39f09330a70993b10456b",
}
FILES = {"dx12": "CivilizationVI_DX12.exe", "dx11": "CivilizationVI.exe"}

# name, dx12 rva, dx11 rva, length, kind ('code' = compared instruction by instruction, 'data')
RANGES = [
    ("Register",          0x7f77c0, 0x7f65b0, 0xaae, "code"),   # FGameSyncManager vtable slot 0
    ("Unregister",        0x7f9200, 0x7f7ff0, 0xac6, "code"),   # vtable slot 1 (entry + body chunks)
    ("Erase",             0x7f9e20, 0x7f8c10, 0x097, "code"),   # hashtable::erase(const_iterator)
    ("DoInsertKey",       0x7f2f30, 0x7f1d30, 0x127, "code"),   # hashtable::DoInsertKey(true_type, key)
    ("IndexOperator",     0x7f2200, 0x7f1000, 0x072, "code"),   # operator[] (vanilla collision log path)
    ("DoRehash",          0x7f3160, 0x7f9ac0, 0x103, "code"),   # hashtable::DoRehash(n)
    ("GetRehashRequired", 0xea2520, 0xe94770, 0x1db, "code"),   # prime_rehash_policy::GetRehashRequired
    ("Alloc",             0xea1dd0, 0xe94030, 0x01d, "code"),   # operator new[](size, name, flags, dbg, file, line)
    ("Free",              0x267cd0, 0x648b70, 0x008, "code"),   # allocator::deallocate(p, n) -> free(p)
    ("Ctor",              0x7f1d50, 0x7f0b50, 0x0e3, "code"),   # FGameSyncManager::FGameSyncManager
    ("PrimeTable",        0x11395f0, 0x1128740, 0x400, "data"), # eastl gPrimeNumberArray[256]
]
VTABLE = {"dx12": 0x104eaf8, "dx11": 0x103f5b8}
SINGLETON = {"dx12": 0x2392ee8, "dx11": 0x235b868}     # report only (not used by the plugin)

# External targets that must correspond (dx12 -> dx11) wherever they occur in the compared code.
PAIRS = {
    0x267cd0: 0x648b70, 0x7f2200: 0x7f1000, 0x7f2f30: 0x7f1d30, 0x7f3160: 0x7f9ac0, 0x7f9e20: 0x7f8c10,
    0xea1dd0: 0xe94030, 0xea2520: 0xe94770, 0x11395f0: 0x1128740, 0x104eaf8: 0x103f5b8, 0x12d7528: 0x129ff28,
}

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)


class PE:
    def __init__(self, path):
        self.data = open(path, "rb").read()
        d = self.data
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        optsz = struct.unpack_from("<H", d, pe + 20)[0]
        opt = pe + 24
        self.base = struct.unpack_from("<Q", d, opt + 24)[0]
        dd = opt + 112
        self.dirs = [struct.unpack_from("<II", d, dd + 8 * i) for i in range(16)]
        self.secs = []
        so = opt + optsz
        for _ in range(nsec):
            name = d[so:so + 8].rstrip(b"\0").decode("latin1")
            vsz, va, rsz, rptr = struct.unpack_from("<IIII", d, so + 8)
            self.secs.append((name, va, vsz, rptr, rsz))
            so += 40
        self.relocs = self._relocs()

    def sec_of(self, rva):
        for s in self.secs:
            if s[1] <= rva < s[1] + max(s[2], s[4]):
                return s
        return None

    def off(self, rva):
        s = self.sec_of(rva)
        if not s or rva - s[1] >= s[4]:
            return None
        return rva - s[1] + s[3]

    def bytes_at(self, rva, n):
        o = self.off(rva)
        return self.data[o:o + n]

    def u64(self, rva):
        return struct.unpack_from("<Q", self.data, self.off(rva))[0]

    def _relocs(self):
        rva, size = self.dirs[5]
        out = []
        if not rva:
            return out
        o = self.off(rva)
        end = o + size
        while o < end:
            page, blk = struct.unpack_from("<II", self.data, o)
            if blk < 8:
                break
            for i in range((blk - 8) // 2):
                e = struct.unpack_from("<H", self.data, o + 8 + 2 * i)[0]
                if e >> 12:
                    out.append(page + (e & 0xFFF))
            o += blk
        return sorted(out)


def fnv1a64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h ^= x
        h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


def norm(pe, rva, n):
    out = []
    for (a, s, mn, op) in MD.disasm_lite(pe.bytes_at(rva, n), rva):
        t = None
        m = re.search(r"\[rip ([+-]) 0x([0-9a-f]+)\]", op)
        if m:
            t = a + s + int(m.group(2), 16) * (-1 if m.group(1) == "-" else 1)
            op = op[:m.start()] + "[rip+T]" + op[m.end():]
        elif (mn.startswith("j") or mn in ("call", "loop")) and op.startswith("0x"):
            t = int(op, 16)
            op = "T"
        out.append((a, s, mn, op, t))
    return out


def disasm(pe, rva, n):
    return [(a, mn, op) for (a, s, mn, op) in MD.disasm_lite(pe.bytes_at(rva, n), rva)]


FAIL = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        FAIL.append(what)


def find_seq(ins, pattern, start=0):
    """pattern: list of (mnemonic, operand-regex). Returns index of first match or -1."""
    for i in range(start, len(ins) - len(pattern) + 1):
        if all(ins[i + j][1] == p[0] and re.fullmatch(p[1], ins[i + j][2]) for j, p in enumerate(pattern)):
            return i
    return -1


def facts(pe, v):
    """The semantic facts the plugin reproduces, checked on the dx12 layout (dx11 is proven identical)."""
    r = {n: (r12 if v == "dx12" else r11) for (n, r12, r11, _, _) in RANGES}
    L = {n: ln for (n, _, _, ln, _) in RANGES}

    def ins(name):
        return disasm(pe, r[name], L[name])

    def rel(name, off):
        return r[name] + off

    # --- DoInsertKey: hash = low 32 bits of the key, % nBuckets(+0x10), chain next at +0x10 ---
    d = ins("DoInsertKey")
    i = find_seq(d, [("mov", r"r15d, dword ptr \[r8\]"), ("mov", r"rbx, rdx"), ("mov", r"r10d, dword ptr \[rcx \+ 0x10\]"),
                     ("xor", "edx, edx"), ("mov", "eax, r15d"), ("mov", "r14, r8"), ("div", "r10d")])
    check(i >= 0, v + " DoInsertKey: bucket = (uint32)key % nBuckets([T+0x10])")
    i = find_seq(d, [("mov", r"rcx, qword ptr \[r14\]"), ("cmp", r"rcx, qword ptr \[rax\]"), ("je", "0x[0-9a-f]+"),
                     ("mov", r"rax, qword ptr \[rax \+ 0x10\]"), ("test", "rax, rax"), ("jne", "0x[0-9a-f]+")])
    check(i >= 0, v + " DoInsertKey: chain walk compares the full 64-bit key, next at +0x10")
    i = find_seq(d, [("mov", r"r9d, dword ptr \[rdi \+ 0x14\]"), ("lea", r"rcx, \[rdi \+ 0x18\]"), ("mov", "r8d, r10d"),
                     ("mov", r"qword ptr \[rsp \+ 0x58\], rsi"), ("lea", r"rdx, \[rsp \+ 0x50\]"),
                     ("mov", r"dword ptr \[rsp \+ 0x20\], 1"), ("call", hex(r["GetRehashRequired"]))])
    check(i >= 0, v + " DoInsertKey: GetRehashRequired(&T->policy(+0x18), &pair, nBuckets, nElements(+0x14), 1)")
    i = find_seq(d, [("xor", "edx, edx"), ("mov", r"dword ptr \[rsp \+ 0x28\], 0"), ("xor", "r9d, r9d"),
                     ("mov", r"qword ptr \[rsp \+ 0x20\], 0"), ("xor", "r8d, r8d"), ("lea", r"ecx, \[rdx \+ 0x18\]"),
                     ("call", hex(r["Alloc"])), ("mov", "rsi, rax"), ("test", "rax, rax"), ("je", "0x[0-9a-f]+"),
                     ("movups", r"xmm0, xmmword ptr \[r14\]"), ("movups", r"xmmword ptr \[rax\], xmm0"),
                     ("mov", r"qword ptr \[rax \+ 0x10\], 0"), ("cmp", r"byte ptr \[rsp \+ 0x50\], 0"), ("je", "0x[0-9a-f]+"),
                     ("xor", "edx, edx"), ("mov", "eax, r15d"), ("div", r"dword ptr \[rsp \+ 0x54\]"), ("mov", "rcx, rdi"),
                     ("mov", "ebp, edx"), ("mov", r"edx, dword ptr \[rsp \+ 0x54\]"), ("call", hex(r["DoRehash"])),
                     ("mov", "eax, ebp"), ("lea", r"rdx, \[rax\*8\]"), ("mov", r"rax, qword ptr \[rdi \+ 8\]"),
                     ("mov", r"rcx, qword ptr \[rdx \+ rax\]"), ("mov", r"qword ptr \[rsi \+ 0x10\], rcx"),
                     ("mov", r"rax, qword ptr \[rdi \+ 8\]"), ("mov", r"qword ptr \[rdx \+ rax\], rsi"),
                     ("inc", r"dword ptr \[rdi \+ 0x14\]")])
    check(i >= 0, v + " DoInsertKey: alloc(0x18,0,0,0,0,0) -> copy {key,value} -> next=0 -> [bucket=key32%new; DoRehash(T,new)]"
                      " -> next=buckets[b]; buckets[b]=node; ++nElements")

    # --- DoRehash: new array (n+1)*8, zeroed, sentinel -1, head-first move, frees old only if oldN > 1 ---
    d = ins("DoRehash")
    i = find_seq(d, [("mov", r"eax, dword ptr \[rcx\]"), ("xor", "edx, edx"), ("mov", r"r8, qword ptr \[rdi \+ 8\]"),
                     ("div", "ebp"), ("mov", r"rax, qword ptr \[rcx \+ 0x10\]"), ("lea", r"rdx, \[r14 \+ rdx\*8\]"),
                     ("mov", r"qword ptr \[r9 \+ r8\], rax"), ("mov", r"rax, qword ptr \[rdx\]"),
                     ("mov", r"qword ptr \[rcx \+ 0x10\], rax"), ("mov", r"qword ptr \[rdx\], rcx")])
    check(i >= 0, v + " DoRehash: node moved to the head of bucket (uint32)key % n")
    check(find_seq(d, [("mov", r"qword ptr \[rbx \+ r14\], 0xffffffffffffffff")]) >= 0, v + " DoRehash: sentinel buckets[n] = -1")
    check(find_seq(d, [("mov", r"dword ptr \[rdi \+ 0x10\], ebp")]) >= 0 and find_seq(d, [("mov", r"qword ptr \[rdi \+ 8\], r14")]) >= 0,
          v + " DoRehash: stores nBuckets(+0x10) and buckets(+8)")

    # --- Erase: unlink, free(T+0x24, node, 0x18), --nElements(+0x14) ---
    d = ins("Erase")
    i = find_seq(d, [("mov", r"rdx, qword ptr \[r10\]"), ("mov", r"rax, qword ptr \[rdx \+ 0x10\]"), ("cmp", "rdx, r9"),
                     ("jne", "0x[0-9a-f]+"), ("mov", r"qword ptr \[r10\], rax")])
    check(i >= 0, v + " Erase: head == node -> *bucket = node->next")
    i = find_seq(d, [("mov", r"rcx, qword ptr \[rax \+ 0x10\]"), ("mov", r"qword ptr \[rdx \+ 0x10\], rcx"),
                     ("lea", r"rcx, \[rdi \+ 0x24\]"), ("mov", "r8d, 0x18"), ("mov", "rdx, r9"), ("call", hex(r["Free"])),
                     ("dec", r"dword ptr \[rdi \+ 0x14\]")])
    check(i >= 0, v + " Erase: pred->next = node->next; free(&T->alloc(+0x24), node, 0x18); --nElements")
    writes = [x for x in d if x[1] == "mov" and re.match(r"qword ptr \[(r10|rdx \+ 0x10)\], ", x[2])]
    check(len(writes) == 2, v + " Erase: exactly two table stores (head or predecessor link) besides the iterator out-param")

    # --- Register: fast path facts ---
    d = ins("Register")
    check(d[0][1:] == ("mov", "qword ptr [rsp + 8], rcx"), v + " Register: entry")
    i = find_seq(d, [("mov", "r14, rdx"), ("mov", "rax, rcx"), ("test", "rdx, rdx"), ("je", hex(rel("Register", 0x6ed))),
                     ("xor", "esi, esi"), ("mov", "r12d, 0x117"), ("cmp", r"qword ptr \[rdx \+ 0x58\], rsi"),
                     ("jne", hex(rel("Register", 0x209)))])
    check(i >= 0, v + " Register: archive == null -> return 0; id = [archive+0x58]; id != 0 -> lookup (else log path)")
    # lookup 1 / 2 and the two branches into the insert path
    i = find_seq(d, [("mov", r"r8, qword ptr \[r14 \+ 0x58\]"), ("test", "r8, r8"), ("je", hex(rel("Register", 0x6ed))),
                     ("mov", r"ecx, dword ptr \[rax \+ 0x20\]"), ("lea", r"r15, \[rax \+ 0x10\]"),
                     ("mov", r"rax, qword ptr \[rax \+ 0x18\]"), ("xor", "edx, edx"), ("mov", r"r9d, dword ptr \[r15 \+ 0x10\]"),
                     ("mov", "r10, rax"), ("mov", r"r11, qword ptr \[rax \+ rcx\*8\]"), ("mov", "eax, r8d"), ("div", "r9d")])
    check(i >= 0, v + " Register: T = this+0x10, end = buckets[nBuckets], bucket = (uint32)id % nBuckets")
    i = find_seq(d, [("cmp", "rax, r11"), ("je", hex(rel("Register", 0xa31)))])
    check(i >= 0, v + " Register: not found -> insert path (+0xa31)")
    i = find_seq(d, [("add", "rdx, 8"), ("cmp", r"qword ptr \[rdx\], r14"), ("je", hex(rel("Register", 0xa31)))])
    check(i >= 0, v + " Register: found and value == archive -> insert path (+0xa31) (value store is a no-op)")
    jumps_into_insert = [x for x in d if x[1].startswith("j") and x[2] == hex(rel("Register", 0xa31))]
    check(len(jumps_into_insert) == 2, v + " Register: exactly two jumps into the insert path")
    # insert path: find; found -> value = archive, return 1; else DoInsertKey({id, rsi}), value = archive, return 1
    tail = [x for x in d if x[0] >= rel("Register", 0xa31)]
    want = [("mov", r"r8, qword ptr \[r14 \+ 0x58\]"), ("xor", "edx, edx"), ("mov", r"r9d, dword ptr \[r15 \+ 0x10\]"),
            ("mov", "eax, r8d"), ("mov", r"r10, qword ptr \[r15 \+ 8\]"), ("div", "r9d"),
            ("mov", r"rdx, qword ptr \[r10 \+ rdx\*8\]"), ("test", "rdx, rdx"), ("je", "0x[0-9a-f]+"), ("nop", ""),
            ("cmp", r"r8, qword ptr \[rdx\]"), ("je", "0x[0-9a-f]+"), ("mov", r"rdx, qword ptr \[rdx \+ 0x10\]"),
            ("test", "rdx, rdx"), ("jne", "0x[0-9a-f]+"), ("mov", r"rdx, qword ptr \[r10 \+ r9\*8\]"), ("mov", "rax, r9"),
            ("cmp", r"rdx, qword ptr \[r10 \+ r9\*8\]"), ("je", "0x[0-9a-f]+"), ("add", "rdx, 8"), ("mov", "al, 1"),
            ("mov", r"qword ptr \[rdx\], r14"), ("jmp", hex(rel("Register", 0x6ef))), ("movzx", r"r9d, byte ptr \[rbp \+ 0x278\]"),
            ("lea", r"rdx, \[rbp - 0x20\]"), ("mov", r"qword ptr \[rsp \+ 0x70\], r8"), ("mov", "rcx, r15"),
            ("lea", r"r8, \[rsp \+ 0x70\]"), ("mov", r"qword ptr \[rsp \+ 0x78\], rsi"), ("call", hex(r["DoInsertKey"])),
            ("mov", r"rax, qword ptr \[rbp - 0x20\]"), ("lea", r"rdx, \[rax \+ 8\]"), ("mov", "al, 1"),
            ("mov", r"qword ptr \[rdx\], r14"), ("jmp", hex(rel("Register", 0x6ef)))]
    check(len(tail) == len(want) and all(t[1] == w[0] and re.fullmatch(w[1], t[2]) for t, w in zip(tail, want)),
          v + " Register: insert path = find; found -> value=archive; else DoInsertKey + value=archive; return 1")
    # rsi is 0 on the direct path into the lookup: xor esi,esi above, not written before +0x209 on that path
    check(d[find_seq(d, [("xor", "esi, esi")])][0] == rel("Register", 0x2f), v + " Register: rsi = 0 before the id test")
    ep = [x for x in d if x[0] == rel("Register", 0x6ed)]
    check(bool(ep) and ep[0][1:] == ("xor", "al, al"), v + " Register: +0x6ed returns 0")

    # --- Unregister: fast path facts ---
    d = ins("Unregister")
    i = find_seq(d, [("test", "rdx, rdx"), ("je", hex(rel("Unregister", 0xac5))), ("mov", "r11, rsp"),
                     ("mov", r"qword ptr \[r11 \+ 8\], rcx"), ("push", "rbp"), ("push", "r15"),
                     ("lea", r"rbp, \[r11 - 0x238\]"), ("sub", "rsp, 0x328"), ("cmp", r"byte ptr \[rdx \+ 0x48\], 0"),
                     ("mov", "r15, rdx"), ("mov", "rax, rcx"), ("je", hex(rel("Unregister", 0xabb)))])
    check(i == 0, v + " Unregister: null -> return; byte [archive+0x48] == 0 -> return")
    i = find_seq(d, [("mov", r"r8, qword ptr \[r15 \+ 0x58\]"), ("test", "r8, r8"), ("je", "0x[0-9a-f]+"),
                     ("mov", r"r9d, dword ptr \[rax \+ 0x20\]"), ("lea", r"r13, \[rax \+ 0x10\]"),
                     ("mov", r"r10, qword ptr \[r13 \+ 8\]"), ("xor", "edx, edx"), ("mov", "eax, r8d"), ("div", "r9d"),
                     ("mov", r"rax, qword ptr \[r10 \+ rdx\*8\]"), ("lea", r"rdx, \[r10 \+ rdx\*8\]")])
    check(i >= 0, v + " Unregister: bucket = (uint32)id % nBuckets, iterator = {node, &buckets[b]}")
    i = find_seq(d, [("cmp", r"qword ptr \[r12 \+ 8\], r15"), ("je", hex(rel("Unregister", 0x490)))])
    check(i >= 0, v + " Unregister: found with value == archive -> erase (+0x490)")
    i = find_seq(d, [("movaps", r"xmm0, xmmword ptr \[rsp \+ 0x50\]"), ("lea", r"r8, \[rsp \+ 0x50\]"),
                     ("lea", r"rdx, \[rbp - 0x70\]"), ("movdqa", r"xmmword ptr \[rsp \+ 0x50\], xmm0"), ("mov", "rcx, r13"),
                     ("call", hex(r["Erase"])), ("jmp", "0x[0-9a-f]+")])
    check(i >= 0 and d[i][0] == rel("Unregister", 0x490), v + " Unregister: +0x490 = Erase(T, &out, &it) then return")
    calls_erase = [x for x in d if x[1] == "call" and x[2] == hex(r["Erase"])]
    check(len(calls_erase) == 1, v + " Unregister: Erase is called once")
    # no store into the archive or the table elsewhere in Unregister
    bad = [x for x in d if x[1] in ("mov", "inc", "dec", "add", "sub", "and", "or") and re.match(r"\w+ ptr \[(r15|r13|r12)", x[2])]
    check(not bad, v + " Unregister: no store through archive (r15) / table (r13) / node (r12)")

    # --- Ctor: layout ---
    d = ins("Ctor")
    i = find_seq(d, [("lea", r"rax, \[rip \+ 0x[0-9a-f]+\]"), ("mov", r"qword ptr \[rcx\], rax"), ("lea", r"rax, \[rip \+ 0x[0-9a-f]+\]"),
                     ("mov", r"dword ptr \[rcx \+ 0x28\], 0x3f800000"), ("mov", r"dword ptr \[rcx \+ 0x2c\], 0x40000000"),
                     ("xor", "ecx, ecx"), ("mov", r"dword ptr \[rdi \+ 0x30\], ecx"), ("mov", r"qword ptr \[rdi \+ 0x20\], 1"),
                     ("mov", r"qword ptr \[rdi \+ 0x18\], rax")])
    check(i >= 0, v + " Ctor: vtable, buckets = empty array, nBuckets = 1, nElements = 0, maxLoad 1.0, growth 2.0, nextResize 0")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", default=GAME)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    pes = {}
    for v in ("dx12", "dx11"):
        p = os.path.join(a.game, FILES[v])
        h = hashlib.sha256(open(p, "rb").read()).hexdigest()
        check(h == SHA[v], "%s sha256 %s" % (v, h))
        pes[v] = PE(p)
    if FAIL:
        return 1
    hashes = {}
    for (name, r12, r11, ln, kind) in RANGES:
        for v, r in (("dx12", r12), ("dx11", r11)):
            pe = pes[v]
            s = pe.sec_of(r)
            check(s is not None and r + ln <= s[1] + s[4], "%s %s 0x%x+0x%x inside %s" % (v, name, r, ln, s[0] if s else "?"))
            rel = [x for x in pe.relocs if r - 7 < x < r + ln]
            check(not rel, "%s %s: no base relocation in range" % (v, name))
            hashes[(v, name)] = fnv1a64(pe.bytes_at(r, ln))
        if kind == "data":
            check(pes["dx12"].bytes_at(r12, ln) == pes["dx11"].bytes_at(r11, ln), "%s identical in dx11 and dx12" % name)
            continue
        A = norm(pes["dx12"], r12, ln)
        B = norm(pes["dx11"], r11, ln)
        same = len(A) == len(B) and sum(x[1] for x in A) == ln
        bad = None
        for x, y in zip(A, B):
            if (x[1], x[2], x[3]) != (y[1], y[2], y[3]):
                bad = "insn %x/%x %s %s | %s %s" % (x[0], y[0], x[2], x[3], y[2], y[3])
                break
            if x[4] is not None:
                if r12 <= x[4] < r12 + ln:
                    if x[4] - r12 != y[4] - r11:
                        bad = "internal jump offset %x" % x[0]
                        break
                elif x[4] in PAIRS and PAIRS[x[4]] != y[4]:
                    bad = "target %x -> %x, expected %x" % (x[4], y[4], PAIRS[x[4]])
                    break
        check(same and bad is None, "%s: dx11 instruction stream identical to dx12 (%d insns)%s" % (name, len(A), "" if bad is None else " - " + bad))
    for v in ("dx12", "dx11"):
        pe = pes[v]
        reg = dict((n, (r12 if v == "dx12" else r11)) for (n, r12, r11, _, _) in RANGES)
        s0 = pe.u64(VTABLE[v]) - pe.base
        s1 = pe.u64(VTABLE[v] + 8) - pe.base
        check(s0 == reg["Register"] and s1 == reg["Unregister"], "%s vtable 0x%x slot0 0x%x slot1 0x%x" % (v, VTABLE[v], s0, s1))
        # The executables have no .reloc directory and IMAGE_FILE_RELOCS_STRIPPED set: they always load at
        # their preferred base, so code and data bytes in memory equal the file bytes and the vtable slots
        # hold base + rva (the plugin compares them with the runtime base + rva anyway).
        chars = struct.unpack_from("<H", pe.data, struct.unpack_from("<I", pe.data, 0x3C)[0] + 22)[0]
        check((VTABLE[v] in pe.relocs and VTABLE[v] + 8 in pe.relocs) or (not pe.relocs and (chars & 1)),
              "%s vtable slots: relocated pointers, or fixed-base image without relocations (relocs %d, characteristics 0x%x)"
              % (v, len(pe.relocs), chars))
        facts(pe, v)
    if FAIL:
        print("\n%d check(s) FAILED - header not written" % len(FAIL))
        return 1
    if a.check:
        print("\nall checks passed (--check: header not written)")
        return 0
    lines = []
    lines.append("// Generated by tools/gen_targets.py from the executables on disk - do not edit.")
    lines.append("// CivilizationVI_DX12.exe sha256 %s" % SHA["dx12"])
    lines.append("// CivilizationVI.exe (DX11) sha256 %s" % SHA["dx11"])
    lines.append("#pragma once")
    lines.append("#include <cstdint>")
    lines.append("namespace sf {")
    lines.append("enum RangeId {")
    for (name, *_rest) in RANGES:
        lines.append("    kR_%s," % name)
    lines.append("    kRangeCount")
    lines.append("};")
    lines.append("struct RangeRef { const char* name; uint32_t rva; uint32_t len; uint64_t fnv; };")
    lines.append("struct ExeTargets { const char* exe; RangeRef r[kRangeCount]; uint32_t vtable; };")
    for v in ("dx12", "dx11"):
        lines.append("static const ExeTargets kTargets%s = { \"%s\", {" % (v.upper(), FILES[v]))
        for (name, r12, r11, ln, kind) in RANGES:
            r = r12 if v == "dx12" else r11
            lines.append("    { \"%s\", 0x%x, 0x%x, 0x%016xull }," % (name, r, ln, hashes[(v, name)]))
        lines.append("}, 0x%x };" % VTABLE[v])
    lines.append("}  // namespace sf")
    open(OUT, "w", newline="\n").write("\n".join(lines) + "\n")
    print("\nall checks passed; wrote", OUT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
