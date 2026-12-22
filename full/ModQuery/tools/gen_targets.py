"""Civ6Perf_ModQuery: verify the address facts against both game executables on disk (read only) and write
src/ModQueryTargets.h. Uses the PE reader and the DX11/DX12 comparison helpers of archive/plugins/SyncFix/tools/gen_targets.py.

Checks: known sha256 of both executables; every range is relocation free; the DX11 and DX12 instruction streams are
identical after replacing rip-relative / call / jmp targets; and the facts the plugin relies on:
  * GetStatement(cache, sql): cache = { connection, vector of { sql pointer, statement } }; looked up by pointer; a
    statement that is still active is reset through slot 0x38; a new one comes from connection slot 0x18 and is cached;
  * callers step a statement through slot 0x20 (bool) and reset it through slot 0x38;
  * GetStatement is only called from the modding code, always with the mod database cache of the service (+0x40);
  * Shutdown frees that cache.
Usage: python gen_targets.py [--check]
"""
import hashlib, importlib.util, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("sf_gen", os.path.join(HERE, "..", "..", "..", "archive", "plugins", "SyncFix", "tools", "gen_targets.py"))
sf = importlib.util.module_from_spec(spec); spec.loader.exec_module(sf)
OUT = os.path.join(HERE, "..", "src", "ModQueryTargets.h")

# name, dx12 rva, dx11 rva, length
RANGES = [
    ("ProcessInput", 0x895320, 0x892c80, 0x234),   # UIManager_ProcessInput(ui, event), first part
    ("GetStatement", 0xf26650, 0xf17a30, 0x0cf),   # statement cache of the mod database
    ("EnabledMods",  0xb416a0, 0xb32af0, 0x949),   # list of enabled mods of a mod group
    ("Shutdown",     0xb406d0, 0xb31b30, 0x1e6),   # closes the mod database
    ("ModList",      0xb42480, 0xb338d0, 0x03a),   # SELECT ModRowId FROM Mods (shows the statement slots)
    ("UIUpdate",     0x89a750, 0x898030, 0x09e),   # UIManager_Update(ui, delta, flag), first part
    ("CompareNoCase",0x992d80, 0x9843f0, 0x1cc),   # compare n wide characters without case, through the C++ locale
]
MODDING = {"dx12": (0xb3e000, 0xb5b000), "dx11": (0xb2f000, 0xb4d000)}


def callers(pe, target):
    out = []
    for name, va, vsz, rptr, rsz in pe.secs:
        if name != ".text": continue
        blob, p = pe.data[rptr:rptr + rsz], -1
        while (p := blob.find(b"\xe8", p + 1)) >= 0 and p + 5 <= len(blob):
            if va + p + 5 + struct.unpack_from("<i", blob, p + 1)[0] == target: out.append(va + p)
    return out


def main():
    pes, hashes = {}, {}
    for v in ("dx12", "dx11"):
        p = os.path.join(sf.GAME, sf.FILES[v])
        h = hashlib.sha256(open(p, "rb").read()).hexdigest()
        sf.check(h == sf.SHA[v], "%s sha256 %s" % (v, h))
        pes[v] = sf.PE(p)
    for (name, r12, r11, ln) in RANGES:
        A, B = sf.norm(pes["dx12"], r12, ln), sf.norm(pes["dx11"], r11, ln)
        same = len(A) == len(B) and sum(x[1] for x in A) == ln and all(x[1:4] == y[1:4] for x, y in zip(A, B))
        same = same and all(x[4] is None or not r12 <= x[4] < r12 + ln or x[4] - r12 == y[4] - r11 for x, y in zip(A, B))
        sf.check(same, "%s: dx11 instruction stream identical to dx12 (%d insns)" % (name, len(A)))
        for v, r in (("dx12", r12), ("dx11", r11)):
            sf.check(not [x for x in pes[v].relocs if r - 7 < x < r + ln], "%s %s: no base relocation" % (v, name))
            hashes[v, name] = sf.fnv1a64(pes[v].bytes_at(r, ln))
    for v, k in (("dx12", 1), ("dx11", 2)):
        pe, R = pes[v], {x[0]: x[k] for x in RANGES}
        d = sf.disasm(pe, R["GetStatement"], 0xcf)
        sf.check(sf.find_seq(d, [("mov", r"rbx, qword ptr \[rcx \+ 8\]"), ("lea", r"rdi, \[rcx \+ 8\]"), ("mov", r"rax, qword ptr \[rcx \+ 0x10\]")]) >= 0
                 and sf.find_seq(d, [("cmp", r"qword ptr \[rbx\], rsi")]) >= 0, v + " GetStatement: vector at cache+8, looked up by sql pointer")
        sf.check(sf.find_seq(d, [("call", r"qword ptr \[rax \+ 0x28\]"), ("test", "al, al"), ("je", ".*"), ("mov", r"rax, qword ptr \[rdi\]"),
                                 ("mov", "rcx, rdi"), ("call", r"qword ptr \[rax \+ 0x38\]")]) >= 0, v + " GetStatement: active cached statement is reset (slot 0x38)")
        sf.check(sf.find_seq(d, [("mov", r"rcx, qword ptr \[rcx\]"), ("test", "rcx, rcx"), ("je", ".*"), ("mov", r"rax, qword ptr \[rcx\]"),
                                 ("or", "r8d, 0xffffffff"), ("call", r"qword ptr \[rax \+ 0x18\]")]) >= 0, v + " GetStatement: new statements from connection slot 0x18")
        d = sf.disasm(pe, R["ModList"], 0x3a)
        sf.check(sf.find_seq(d, [("add", "rcx, 0x40")]) >= 0 and sf.find_seq(d, [("call", hex(R["GetStatement"]))]) >= 0
                 and sf.find_seq(d, [("call", r"qword ptr \[rdx \+ 0x20\]"), ("test", "al, al")]) >= 0, v + " ModList: cache at service+0x40, Step = slot 0x20 (bool)")
        c = callers(pe, R["GetStatement"])
        sf.check(len(c) == 67 and all(MODDING[v][0] <= x < MODDING[v][1] for x in c), "%s GetStatement: %d call sites, all in the modding code" % (v, len(c)))
        d = sf.disasm(pe, R["Shutdown"], 0x1e6)
        sf.check(sf.find_seq(d, [("lea", r"rcx, \[rdi \+ 0x40\]"), ("call", ".*")]) >= 0, v + " Shutdown: frees the cache at service+0x40")
        d = sf.disasm(pe, R["CompareNoCase"], 0x1cc)
        sf.check(sf.find_seq(d, [("cmp", "r12w, bx"), ("jne", ".*"), ("cmp", r"word ptr \[rdi\], 0"), ("je", ".*"), ("inc", "rsi"), ("add", "rdi, 2"),
                                 ("add", "r15, 2"), ("cmp", "rsi, rbp"), ("jb", ".*"), ("xor", "eax, eax")]) >= 0, v + " CompareNoCase: character by character, stops at the terminator, 0 = equal")
        sf.check(sf.find_seq(d, [("or", "eax, 0xffffffff"), ("cmp", "si, bx"), ("cmova", "eax, r13d")]) >= 0, v + " CompareNoCase: -1 / 1 from the first different character alone")
        d = sf.disasm(pe, R["UIUpdate"], 0x50)
        sf.check(sf.find_seq(d, [("movaps", "xmm7, xmm1"), ("movzx", "edi, r8b")]) >= 0, v + " UIUpdate: arguments (ui, float delta, bool)")
    if sf.FAIL:
        print("%d check(s) FAILED - header not written" % len(sf.FAIL)); return 1
    if "--check" in sys.argv: return 0
    L = ["// Generated by tools/gen_targets.py from the executables on disk - do not edit."]
    L += ["// %s sha256 %s" % (sf.FILES[v], sf.SHA[v]) for v in ("dx12", "dx11")]
    L += ["#pragma once", "#include <cstdint>", "namespace mq {", "enum RangeId { " + ", ".join("kR_" + x[0] for x in RANGES) + ", kRangeCount };",
          "struct RangeRef { const char* name; uint32_t rva; uint32_t len; uint64_t fnv; };",
          "struct ExeTargets { const char* exe; RangeRef r[kRangeCount]; };"]
    for v, k in (("dx12", 1), ("dx11", 2)):
        L.append('static const ExeTargets kTargets%s = { "%s", {' % (v.upper(), sf.FILES[v]))
        L += ['    { "%s", 0x%x, 0x%x, 0x%016xull },' % (x[0], x[k], x[3], hashes[v, x[0]]) for x in RANGES]
        L.append("} };")
    L.append("}  // namespace mq")
    open(OUT, "w", newline="\n").write("\n".join(L) + "\n")
    print("wrote", os.path.normpath(OUT)); return 0


if __name__ == "__main__":
    sys.exit(main())
