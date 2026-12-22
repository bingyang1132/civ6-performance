"""Civ6Perf_SaveList: verify the address facts against both game executables on disk (read only) and write
src/SaveListTargets.h. Uses the PE reader and the DX11/DX12 comparison helpers of archive/plugins/SyncFix/tools/gen_targets.py.

Checks: known sha256 of both executables; every range is relocation free; the DX11 and DX12 instruction streams are
identical after replacing rip-relative / call / jmp targets; and the facts the plugin relies on:
  * FileIStream vtable (written by the constructor) slot 0x30 = StreamRead, the only reader used by the header parser;
  * StreamRead reads through ReadFileAt(stream+8, offset, length, *buffer, &got) and advances stream+0x60;
  * ReadFileAt = ReadFile with an OVERLAPPED offset; stores offset+got in file+0x10 and *got; EOF is not an error;
  * the file is opened without FILE_FLAG_OVERLAPPED (synchronous handle).
Usage: python gen_targets.py [--check]
"""
import hashlib, importlib.util, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("sf_gen", os.path.join(HERE, "..", "..", "..", "archive", "plugins", "SyncFix", "tools", "gen_targets.py"))
sf = importlib.util.module_from_spec(spec); spec.loader.exec_module(sf)
OUT = os.path.join(HERE, "..", "src", "SaveListTargets.h")

# name, dx12 rva, dx11 rva, length
RANGES = [
    ("ReadHeader",   0x16a580, 0x169c40, 0x093),   # reads version + TypedVariantMap from a stream
    ("ReadFileAt",   0x997410, 0x988a80, 0x0b0),   # Platform::ReadFileAt(file, offset, length, dst, &got)
    ("StreamRead",   0x9a0640, 0x991c50, 0x085),   # FileIStream vtable slot 0x30
    ("StreamCtor",   0x9a03c0, 0x9919e0, 0x04e),   # writes the vtable, file at +8, position at +0x60
    ("OpenFile",     0x996630, 0x987ca0, 0x0b5),   # flags: synchronous, sequential scan
    ("MapParse",     0x7adf10, 0x7acb30, 0x354),   # TypedVariantMap unserialize
    ("RecordParse",  0x7a8a70, 0x7a7800, 0x0e1),   # TypedVariant unserialize
    ("ValueParse",   0x7a3410, 0x7a2020, 0x3d5),   # value unserialize
    ("ProcessQuery", 0x165b60, 0x165220, 0x121),   # runs one pending save-list query (timing only)
]
# used by the offline test only (not verified by the plugin)
TEST = {"dx11": dict(OpenStream=0x991b20, CheckMagic=0x169bb0, CloseStream=0x991af0, MapCtor=0x7a4ce0, MapDtor=0x7a4e00)}


def vtable_of(pe, ctor):
    for (a, s, mn, op) in sf.MD.disasm_lite(pe.bytes_at(ctor, 0x20), ctor):
        m = re.fullmatch(r"rax, \[rip \+ 0x([0-9a-f]+)\]", op)
        if mn == "lea" and m:
            return a + s + int(m.group(1), 16)
    return None


def main():
    pes, hashes, vt = {}, {}, {}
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
        vt[v] = vtable_of(pe, R["StreamCtor"])
        sf.check(vt[v] and pe.u64(vt[v] + 0x30) - pe.base == R["StreamRead"], "%s FileIStream vtable 0x%x slot 0x30 = StreamRead" % (v, vt[v] or 0))
        d = [(a, m, o) for a, m, o in sf.disasm(pe, R["StreamRead"], 0x85)]
        sf.check(sf.find_seq(d, [("mov", r"r9, qword ptr \[r9\]"), ("call", hex(R["ReadFileAt"])), ("mov", r"rax, qword ptr \[rsp \+ 0x40\]"),
                                 ("add", r"qword ptr \[rbx \+ 0x60\], rax")]) >= 0, v + " StreamRead: ReadFileAt, then position += got")
        sf.check(sf.find_seq(d, [("lea", r"rcx, \[rbx \+ 8\]")]) >= 0, v + " StreamRead: file object at stream+8")
        d = sf.disasm(pe, R["ReadFileAt"], 0xb0)
        sf.check(sf.find_seq(d, [("mov", r"ecx, dword ptr \[rsp \+ 0x70\]"), ("lea", r"rax, \[rcx \+ rbp\]"), ("mov", r"qword ptr \[r14 \+ 0x10\], rax"),
                                 ("mov", r"rax, qword ptr \[rsp \+ 0x90\]"), ("test", "rax, rax"), ("je", ".*"), ("mov", r"qword ptr \[rax\], rcx"),
                                 ("xor", "eax, eax")]) >= 0, v + " ReadFileAt: file+0x10 = offset+got, *got = got, return 0")
        sf.check(sf.find_seq(d, [("cmp", "eax, 0x26"), ("je", ".*"), ("mov", "eax, 1")]) >= 0, v + " ReadFileAt: only ERROR_HANDLE_EOF is not an error")
        d = sf.disasm(pe, R["OpenFile"], 0xb5)
        sf.check(sf.find_seq(d, [("mov", "r8d, 0x8000080")]) >= 0 and sf.find_seq(d, [("mov", "edx, 0x10000080")]) >= 0,
                 v + " OpenFile: flags without FILE_FLAG_OVERLAPPED")
    if sf.FAIL:
        print("%d check(s) FAILED - header not written" % len(sf.FAIL)); return 1
    if "--check" in sys.argv: return 0
    L = ["// Generated by tools/gen_targets.py from the executables on disk - do not edit."]
    L += ["// %s sha256 %s" % (sf.FILES[v], sf.SHA[v]) for v in ("dx12", "dx11")]
    L += ["#pragma once", "#include <cstdint>", "namespace sl {", "enum RangeId { " + ", ".join("kR_" + x[0] for x in RANGES) + ", kRangeCount };",
          "struct RangeRef { const char* name; uint32_t rva; uint32_t len; uint64_t fnv; };",
          "struct ExeTargets { const char* exe; RangeRef r[kRangeCount]; uint32_t streamVtable; };"]
    for v, k in (("dx12", 1), ("dx11", 2)):
        L.append('static const ExeTargets kTargets%s = { "%s", {' % (v.upper(), sf.FILES[v]))
        L += ['    { "%s", 0x%x, 0x%x, 0x%016xull },' % (x[0], x[k], x[3], hashes[v, x[0]]) for x in RANGES]
        L.append("}, 0x%x };" % vt[v])
    L.append("}  // namespace sl")
    open(OUT, "w", newline="\n").write("\n".join(L) + "\n")
    print("wrote", os.path.normpath(OUT)); return 0


if __name__ == "__main__":
    sys.exit(main())
