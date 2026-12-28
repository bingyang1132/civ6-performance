"""Civ6Perf_Terrain: verify the address facts against both game executables on disk (read only) and write
src/TerrainTargets.h. Uses the PE reader and comparison helpers of SyncFix's tools/gen_targets.py.

Checks: known sha256 of both executables; every range is relocation free; the DX11 and DX12 instruction streams are
identical after replacing rip-relative / call / jmp targets, calls between the ranges match, and the float constants
have the same values; and the facts the plugin relies on:
  * Alloc = _aligned_malloc and Release = _aligned_free, so blocks from Alloc can be freed by the game;
  * the list lives in two arrays of the terrain object, +0x1298 (tile records) and +0x12b0 (plots), and in the WHOLE
    executable only Ctor, Dtor, TilePlots, ReadQuarter and ReadTiles touch them; the readers only read;
  * Dtor frees both blocks with Release; TilePlots has exactly one caller.
Usage: python gen_targets.py [--check]
"""
import hashlib, importlib.util, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
SF = [os.path.join(HERE, "..", "..", "..", "archive", "plugins", "SyncFix", "tools", "gen_targets.py"),   # public repository
      os.path.join(HERE, "..", "..", "Civ6Perf_SyncFix", "tools", "gen_targets.py")]
spec = importlib.util.spec_from_file_location("sf_gen", next(p for p in SF if os.path.exists(p)))
sf = importlib.util.module_from_spec(spec); spec.loader.exec_module(sf)
OUT = os.path.join(HERE, "..", "src", "TerrainTargets.h")

# name, dx12 rva, dx11 rva, length
RANGES = [
    ("TilePlots",   0x6098e0, 0x608050, 0x6f0),   # fills the list; the only hook
    ("GridSize",    0xc6e710, 0xc60240, 0x00a),   # tile grid -> width, height
    ("TileAt",      0xc6e6d0, 0xc60200, 0x01a),   # tile grid -> tile (0x3b0 bytes each)
    ("HexCorners",  0xa5d090, 0xa4ec60, 0x394),
    ("PointBounds", 0x98b090, 0x97c5d0, 0x0f0),
    ("GrowRecords", 0x60c1d0, 0x60a670, 0x0d7),   # exact size, old block released
    ("Alloc",       0x990c80, 0x9822f0, 0x01e),
    ("Release",     0x990bc0, 0x982210, 0x007),
    ("Ctor",        0x608d90, 0x607500, 0x196),
    ("Dtor",        0x609220, 0x607990, 0x0a7),
    ("ReadQuarter", 0x60ade0, 0x609550, 0x07f),   # returns count and first plot of one quarter
    ("ReadTiles",   0x610f30, 0x60f3d0, 0xb81),   # walks all quarters of the tiles to update
]


def import_name(pe, slot):
    o = pe.off(pe.dirs[1][0])
    while True:
        ilt, _, _, name, iat = struct.unpack_from("<IIIII", pe.data, o); o += 20
        if not name: return None
        k = 0
        while True:
            v = struct.unpack_from("<Q", pe.data, pe.off(ilt or iat) + 8 * k)[0]
            if not v: break
            if iat + 8 * k == slot and not v >> 63:
                p = pe.off(v & 0x7fffffff) + 2
                return pe.data[p:pe.data.index(b"\0", p)].decode()
            k += 1


def users(pe, offset):
    """Start of every function (exception table) with an instruction using [reg+offset] or adding the offset."""
    rva, size = pe.dirs[3]
    funcs = [struct.unpack_from("<III", pe.data, pe.off(rva) + i) for i in range(0, size, 12)]
    root = {}
    for b, e, u in funcs:                              # chained entries belong to the function they point to
        n = (b, e, u)
        while pe.data[pe.off(n[2])] >> 3 & 4:
            o = pe.off(n[2]); n = struct.unpack_from("<III", pe.data, o + 4 + 2 * ((pe.data[o + 2] + 1) & ~1))
        root[b] = n[0]
    pat, out = struct.pack("<I", offset), set()
    for b, e, u in funcs:
        if not b: continue
        code = pe.bytes_at(b, e - b)
        if pat not in code: continue
        for a, s, mn, op in sf.MD.disasm_lite(code, b):
            if re.search(r"(\+ |, )0x%x\b" % offset, op) and "rsp" not in op and "rbp" not in op: out.add(root[b])
    return out


def main():
    pes, hashes = {}, {}
    for v in ("dx12", "dx11"):
        p = os.path.join(sf.GAME, sf.FILES[v])
        h = hashlib.sha256(open(p, "rb").read()).hexdigest()
        sf.check(h == sf.SHA[v], "%s sha256 %s" % (v, h))
        pes[v] = sf.PE(p)
    pair = {x[1]: x[2] for x in RANGES}
    for name, r12, r11, ln in RANGES:
        A, B = sf.norm(pes["dx12"], r12, ln), sf.norm(pes["dx11"], r11, ln)
        same = len(A) == len(B) and sum(x[1] for x in A) == ln and all(x[1:4] == y[1:4] for x, y in zip(A, B))
        same = same and all(x[4] is None or not r12 <= x[4] < r12 + ln or x[4] - r12 == y[4] - r11 for x, y in zip(A, B))
        same = same and all(x[4] not in pair or pair[x[4]] == y[4] for x, y in zip(A, B))
        sf.check(same, "%s: dx11 instruction stream identical to dx12 (%d insns)" % (name, len(A)))
        consts = [(x, y) for x, y in zip(A, B) if "[rip+T]" in x[3] and x[2].endswith(("ss", "ps", "sd")) ]
        sf.check(all(pes["dx12"].bytes_at(x[4], n) == pes["dx11"].bytes_at(y[4], n) for x, y in consts for n in [16 if x[2].endswith("ps") else 4]),
                 "%s: %d float constants equal" % (name, len(consts)))
        for v, r in (("dx12", r12), ("dx11", r11)):
            sf.check(not [x for x in pes[v].relocs if r - 7 < x < r + ln], "%s %s: no base relocation" % (v, name))
            hashes[v, name] = sf.fnv1a64(pes[v].bytes_at(r, ln))
    for v, k in (("dx12", 1), ("dx11", 2)):
        pe, R = pes[v], {x[0]: x[k] for x in RANGES}
        L = {x[0]: x[3] for x in RANGES}
        for fn, want in (("Alloc", "_aligned_malloc"), ("Release", "_aligned_free")):
            t = [x for x in sf.norm(pe, R[fn], L[fn]) if x[2] == "jmp"][-1]
            sf.check(import_name(pe, t[4]) == want, "%s %s -> %s" % (v, fn, want))
        five = {R[n] for n in ("Ctor", "Dtor", "TilePlots", "ReadQuarter", "ReadTiles")}
        sf.check(users(pe, 0x1298) == five, "%s: only 5 functions use +0x1298 (tile records)" % v)
        other = users(pe, 0x12b0) - five
        sf.check(five <= users(pe, 0x12b0) and all(o > 0xc00000 for o in other), "%s: +0x12b0 (plots): the same 5; other classes: %s" % (v, [hex(o) for o in sorted(other)]))
        d = sf.disasm(pe, R["Dtor"], L["Dtor"])
        sf.check(sf.find_seq(d, [("mov", r"rcx, qword ptr \[rcx \+ 0x12b0\]"), ("call", hex(R["Release"])), ("mov", r"rcx, qword ptr \[rdi \+ 0x1298\]"),
                                 ("call", hex(R["Release"]))]) >= 0, v + " Dtor: Release(plots), Release(records)")
        for fn in ("ReadQuarter", "ReadTiles"):
            bad = [o for a, m, o in sf.disasm(pe, R[fn], L[fn]) if re.match(r"\w+ ptr \[r\w+ \+ 0x12[9abc][0-9a-f]\]", o) and re.search(r"12(98|a0|a8|b0|b8|c0)\]", o)]
            sf.check(not bad, "%s %s: never writes the arrays" % (v, fn))
        blob, n, lo, hi = pe.data, 0, pe.off(0x1000), pe.off(0xf00000)
        i = blob.find(b"\xe8", lo)
        while 0 <= i < hi:
            if (i - lo + 0x1000 + 5 + struct.unpack_from("<i", blob, i + 1)[0]) == R["TilePlots"]: n += 1
            i = blob.find(b"\xe8", i + 1)
        sf.check(n == 1, "%s TilePlots: one direct caller" % v)
    if sf.FAIL:
        print("%d check(s) FAILED - header not written" % len(sf.FAIL)); return 1
    if "--check" in sys.argv: return 0
    L = ["// Generated by tools/gen_targets.py from the executables on disk - do not edit."]
    L += ["// %s sha256 %s" % (sf.FILES[v], sf.SHA[v]) for v in ("dx12", "dx11")]
    L += ["#pragma once", "#include <cstdint>", "namespace tt {", "enum RangeId { " + ", ".join("kR_" + x[0] for x in RANGES) + ", kRangeCount };",
          "struct RangeRef { const char* name; uint32_t rva; uint32_t len; uint64_t fnv; };",
          "struct ExeTargets { const char* exe; RangeRef r[kRangeCount]; };"]
    for v, k in (("dx12", 1), ("dx11", 2)):
        L.append('static const ExeTargets kTargets%s = { "%s", {' % (v.upper(), sf.FILES[v]))
        L += ['    { "%s", 0x%x, 0x%x, 0x%016xull },' % (x[0], x[k], x[3], hashes[v, x[0]]) for x in RANGES]
        L.append("} };")
    L.append("}  // namespace tt")
    open(OUT, "w", newline="\n").write("\n".join(L) + "\n")
    print("wrote", os.path.normpath(OUT)); return 0


if __name__ == "__main__":
    sys.exit(main())
