"""Read-only: parse one "Updating game content" block of a Civ6 Modding.log into the ordered
list of applied components and their files, and resolve every file to a path on disk.

Sources:
  * Modding.log "Target in-game actions (in order of application)" list: mod id + component ids;
  * the "Applying Component - X (Type)" / "<Type> - Loading <file>" lines that follow
    (actual order, with timestamps; per-file in-game time = gap to the next log line);
  * a COPY of %LOCALAPPDATA%\\...\\Mods.sqlite (ScannedFiles.Path of each ModId) for mod folders.

Usage (CLI): python modlog_components.py LOGDIR BLOCK MODS_SQLITE_COPY [--types UpdateDatabase]
  BLOCK is 1-based (n-th "Updating game content" block), or -1 for the last one.
"""
import os
import re
import sqlite3
import sys

# game folder: resolves the "../../../" mod paths of the DLCs in Mods.sqlite
GAME = os.environ.get("CIV6_GAME_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI")
TS = re.compile(r"^\[(\d+\.\d+)\]\s?(.*)$")


def read_lines(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = TS.match(line.rstrip("\n"))
            if m:
                out.append((float(m.group(1)), m.group(2)))
    return out


def block_bounds(lines, block):
    starts = [i for i, (_, m) in enumerate(lines) if m.startswith("Updating game content")]
    s = starts[block - 1] if block > 0 else starts[block]
    nxt = [i for i in starts if i > s]
    e = nxt[0] if nxt else len(lines)
    return s, e


def parse_block(lines, s, e):
    """returns dict with target list, applied components, markers"""
    target = []  # (mod_id, mod_title, comp_id, comp_type)
    i = s
    while i < e and not lines[i][1].startswith("Target in-game actions"):
        i += 1
    i += 1
    cur_mod = None
    while i < e:
        m = lines[i][1]
        mm = re.match(r"^ \* (.+) \((\w+)\)$", m)
        if m == " * Unknown Component":
            target.append((cur_mod[0], cur_mod[1], "Unknown Component", ""))
        elif mm:
            target.append((cur_mod[0], cur_mod[1], mm.group(1), mm.group(2)))
        else:
            mo = re.match(r"^([0-9A-Fa-f{}-]{30,40}) \((.*)\)$", m)
            if mo:
                cur_mod = (mo.group(1), mo.group(2))
            else:
                break
        i += 1
    markers = {}
    applied = []  # dict(comp, type, t0, t1, files=[(kind, file, t0, t1)])
    a0 = None
    for j in range(i, e):
        t, m = lines[j]
        for key in ("Applying mod components.", "Modding Framework - Applying Components",
                    "Modding Framework - Finished Apply Components", "Reverted Gameplay database",
                    "Rebuilding gameplay database", "Updated gameplay database with GameCore data",
                    "Localization database has been updated", "Initializing Gameplay DLL",
                    "Performing post configure processing", "Successfully reconfigured game",
                    "Game content needs to change", "Saving a debug version"):
            if m.startswith(key) and key not in markers:
                markers[key] = t
        mc = re.match(r"^Applying Component - (.+) \((\w+)\)$", m)
        if m == "Applying Component - Unknown Component":
            mc = ("Unknown Component", "")
        elif mc:
            mc = (mc.group(1), mc.group(2))
        if mc:
            if applied:
                applied[-1]["t1"] = t
            applied.append({"comp": mc[0], "type": mc[1], "t0": t, "t1": None, "files": []})
            continue
        if m.startswith("Modding Framework - Finished Apply Components"):
            if applied and applied[-1]["t1"] is None:
                applied[-1]["t1"] = t
            a0 = j
            break
        mf = re.match(r"^(\w+) - Loading (.+)$", m)
        if mf and applied:
            nt = lines[j + 1][0] if j + 1 < e else t
            applied[-1]["files"].append((mf.group(1), mf.group(2), t, nt))
    return {"target": target, "applied": applied, "markers": markers}


def mod_paths(mods_sqlite):
    c = sqlite3.connect(f"file:{mods_sqlite}?mode=ro", uri=True)
    out = {}
    for mid, p in c.execute("select m.ModId, s.Path from Mods m join ScannedFiles s using(ScannedFileRowId)"):
        if p.startswith("../../../"):
            p = os.path.join(GAME, p[9:])
        out.setdefault(mid.lower(), []).append(os.path.normpath(p))
    c.close()
    return out


def components(logdir, block, mods_sqlite):
    lines = read_lines(os.path.join(logdir, "Modding.log"))
    s, e = block_bounds(lines, block)
    b = parse_block(lines, s, e)
    paths = mod_paths(mods_sqlite)
    tgt = b["target"]
    app = b["applied"]
    if len(tgt) != len(app):
        raise SystemExit(f"target {len(tgt)} vs applied {len(app)} components differ")
    out = []
    for (mid, title, cid, ctype), a in zip(tgt, app):
        if (cid, ctype) != (a["comp"], a["type"]):
            raise SystemExit(f"order mismatch {cid} vs {a['comp']}")
        cands = paths.get(mid.lower(), [])
        files = []
        for kind, f, t0, t1 in a["files"]:
            resolved = None
            for mi in cands:
                p = os.path.normpath(os.path.join(os.path.dirname(mi), f))
                if os.path.exists(p):
                    resolved = p
                    break
            files.append({"kind": kind, "rel": f, "path": resolved, "t0": t0, "t1": t1})
        out.append({"mod": mid, "title": title, "modinfo": cands[0] if cands else None,
                    "comp": cid, "type": ctype, "t0": a["t0"], "t1": a["t1"], "files": files})
    return out, b["markers"]


def main():
    logdir, block, mods = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    types = None
    if "--types" in sys.argv:
        types = set(sys.argv[sys.argv.index("--types") + 1].split(","))
    comps, markers = components(logdir, block, mods)
    for k, v in sorted(markers.items(), key=lambda x: x[1]):
        print(f"marker {v:.3f} {k}")
    nmiss = 0
    for c in comps:
        if types and c["type"] not in types:
            continue
        for f in c["files"]:
            if f["path"] is None:
                nmiss += 1
                print("MISSING", c["mod"], c["comp"], f["rel"])
    n = sum(len(c["files"]) for c in comps if not types or c["type"] in types)
    print(f"{len(comps)} components, {n} files of selected types, {nmiss} unresolved")


if __name__ == "__main__":
    main()
