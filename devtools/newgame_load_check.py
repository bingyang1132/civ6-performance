"""Read-only checks for the in-game test of AutoCivPerf_Load.

  python newgame_load_check.py summary [LOGDIR]
      per "Updating game content" block: time to apply components, summed UpdateDatabase file time,
      DL_Requirements.sql / HD_Last.sql / Ruivo core file times, whether the AutoCivPerf components
      ran, gameplay-DB errors logged during the block; then the LoadGameViewState stage lines.
  python newgame_load_check.py order LOGDIR_A BLOCK_A LOGDIR_B BLOCK_B
      compares the component order of two blocks, ignoring AutoCivPerf_* / Civ6Performance_* components
      (adding a mod must not reorder the others).
LOGDIR defaults to the live Logs folder. Nothing is written.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from modlog_components import read_lines, block_bounds, parse_block  # noqa: E402

LOGDIR = os.path.expandvars(r"%LOCALAPPDATA%\Firaxis Games\Sid Meier's Civilization VI\Logs")
# component id prefixes of the index mod: development copy and the released "Civ6 Performance" mod
OURS = ("AutoCivPerf_", "Civ6Performance_")
WATCH = ["UpdateDataBase/DL_Requirements.sql", "UpdateDataBase/HD_Last.sql",
         "NEW_ADJACENCY_BONUS_BY_RUIVO_CORE_INSERT.sql"]


def blocks(logdir):
    lines = read_lines(os.path.join(logdir, "Modding.log"))
    n = sum(1 for _, m in lines if m.startswith("Updating game content"))
    for b in range(1, n + 1):
        s, e = block_bounds(lines, b)
        yield b, lines, parse_block(lines, s, e)


def db_errors(logdir, t0, t1):
    out = []
    p = os.path.join(logdir, "Database.log")
    if not os.path.exists(p):
        return out
    for t, m in read_lines(p):
        if t0 <= t <= t1 and m.startswith("[Gameplay]") and "ERROR" in m:
            out.append(m)
    return out


def summary(logdir):
    for b, lines, blk in blocks(logdir):
        mk = blk["markers"]
        a0 = mk.get("Applying mod components.")
        a1 = mk.get("Modding Framework - Finished Apply Components")
        if a0 is None or a1 is None:
            print(f"block {b}: no component application (content unchanged or incomplete)")
            continue
        upd = 0.0
        watch = {}
        ours = []
        for c in blk["applied"]:
            if c["comp"].startswith(OURS):
                ours.append((c["comp"], round((c["t1"] or c["t0"]) - c["t0"], 3)))
            for kind, f, t0, t1 in c["files"]:
                if kind == "UpdateDatabase":
                    upd += t1 - t0
                    for w in WATCH:
                        if f.replace("\\", "/").endswith(w):
                            watch[w.split("/")[-1]] = round(t1 - t0, 2)
        errs = db_errors(logdir, a0, a1 + 1.0)
        print(f"block {b}: apply components {a1 - a0:6.2f}s | UpdateDatabase files {upd:6.2f}s | {watch}")
        print(f"         AutoCivPerf components: {ours or 'NOT APPLIED'}")
        print(f"         gameplay DB errors in block: {len(errs)}")
        for e in errs:
            print(f"           {e[:160]}")
    p = os.path.join(logdir, "LoadGameViewState.log")
    if os.path.exists(p):
        print("\n== LoadGameViewState.log ==")
        for l in open(p, encoding="utf-8", errors="replace"):
            if re.search(r"took|Begin|PostLoad", l):
                print("  " + l.rstrip())


def order(la, ba, lb, bb):
    def seq(logdir, b):
        lines = read_lines(os.path.join(logdir, "Modding.log"))
        s, e = block_bounds(lines, b)
        return [(c["comp"], c["type"]) for c in parse_block(lines, s, e)["applied"]
                if not c["comp"].startswith(OURS)]
    A, B = seq(la, ba), seq(lb, bb)
    if A == B:
        print(f"same order: {len(A)} components (AutoCivPerf_* / Civ6Performance_* ignored)")
        return 0
    import difflib
    print(f"ORDER DIFFERS: {len(A)} vs {len(B)} components")
    for l in list(difflib.unified_diff([f"{x} ({y})" for x, y in A], [f"{x} ({y})" for x, y in B],
                                       lineterm="", n=1))[:60]:
        print("  " + l)
    return 1


def main():
    a = sys.argv[1:]
    if not a or a[0] == "summary":
        summary(a[1] if len(a) > 1 else LOGDIR)
    elif a[0] == "order":
        sys.exit(order(a[1], int(a[2]), a[3], int(a[4])))
    else:
        print(__doc__)


if __name__ == "__main__":
    main()
