"""Offline equivalence + call-count test for AutoCivPerf_LoadScreen (AutoCiv MVP5/C).

Runs harness.lua inside Civilization VI's own Lua VM (Havok Script, via hks.py in this folder;
the DLL is only loaded from the game folder, the game is not started) for every combination of
  includer: in-game LoadGameMenu.lua (vanilla), front-end LoadGameMenu.lua (SyncPresetMods v40 copy),
            in-game SaveGameMenu.lua (vanilla)
  shared:   original LoadSaveMenu_Shared.lua  vs  the AutoCivPerf replacement
and compares, step by step, every UI-visible call (texts, icons, disabled/hidden states, popups,
Network.LoadGame/SaveGame) and counts Modding.* calls.

Usage: python run_harness.py [--json OUT.json] [--game GAME_DIR] [--mod FILE.lua] [--spm FILE.lua]
  --game  read the original LoadSaveMenu_Shared.lua / LoadGameMenu.lua / SaveGameMenu.lua from this game
          folder (read-only); default: environment variable CIV6_GAME_DIR (required)
  --mod   replacement LoadSaveMenu_Shared.lua to test (default: ../../Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua)
  --spm   SyncPresetMods' LoadGameMenu.lua (Workshop 3793501159) as the front-end includer; with --game and
          without --spm that includer is left out
Each combination runs in its own subprocess (a native crash cannot take down the driver).
Also fails if the replacement prints a log line on (almost) every background frame.
"""
import argparse, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))           # repository root
SCR = os.path.join(HERE, "no-default-inputs")   # public copy: --game is required
LUAHOST = HERE
FILES = {
    "orig": os.path.join(SCR, "vanilla_LoadSaveMenu_Shared.lua"),
    "mod": os.path.join(ROOT, "Civ6Performance", "UI", "FrontEnd", "LoadSaveMenu_Shared.lua"),
}
INCLUDERS = [
    ("ingame_LoadGameMenu", os.path.join(SCR, "vanilla_LoadGameMenu.lua"), "load"),
    ("frontend_LoadGameMenu_SPM", os.path.join(SCR, "SPM_LoadGameMenu.lua"), "load"),
    ("ingame_SaveGameMenu", os.path.join(SCR, "vanilla_SaveGameMenu.lua"), "save"),
]


def configure(game=None, mod=None, spm=None):
    """Point FILES / INCLUDERS at a game folder (read-only) and/or another replacement file."""
    if game:
        ui = os.path.join(game, "Base", "Assets", "UI")
        FILES["orig"] = os.path.join(ui, "FrontEnd", "LoadSaveMenu_Shared.lua")
        INCLUDERS[:] = [("ingame_LoadGameMenu", os.path.join(ui, "FrontEnd", "LoadGameMenu.lua"), "load")]
        if spm:
            INCLUDERS.append(("frontend_LoadGameMenu_SPM", spm, "load"))
        INCLUDERS.append(("ingame_SaveGameMenu", os.path.join(ui, "Menus", "SaveGameMenu.lua"), "save"))
        os.environ["CIV6_GAME_DIR"] = game
    elif spm:
        INCLUDERS[1] = ("frontend_LoadGameMenu_SPM", spm, "load")
    if mod:
        FILES["mod"] = os.path.abspath(mod)
    for p in [FILES["orig"], FILES["mod"]] + [x[1] for x in INCLUDERS]:
        if not os.path.isfile(p):
            sys.exit("missing input file: " + p)


VARIANTS = {
    "default": {},
    "dup_rows_differ": {"H_DUP_DIFFERENT_NAME": True},
    "dup_rows_differ_both_listed": {"H_DUP_DIFFERENT_NAME": True, "H_INSTALLED_BOTH_ROWS": True},
}


def run_one(includer_name, includer, mode, shared, variant):
    sys.path.insert(0, LUAHOST)
    from hks import HksState
    L = HksState()
    L.register("__read", lambda p: open(p, "rb").read())
    L.set_global("H_INCLUDER", includer)
    L.set_global("H_INCLUDER_NAME", os.path.basename(includer))
    L.set_global("H_SHARED", shared)
    L.set_global("H_MODE", mode)
    for k, v in VARIANTS[variant].items():
        L.set_global(k, v)
    L.run_file(os.path.join(HERE, "harness.lua"))
    try:
        L.call("H_Run")
        fatal = None
    except Exception as e:  # noqa: BLE001
        fatal = str(e)
    H = L.get_global("H")
    H["fatal"] = fatal
    return H


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--one", nargs=5, metavar=("NAME", "INCLUDER", "MODE", "SHARED", "VARIANT"))
    ap.add_argument("--json")
    ap.add_argument("--game")
    ap.add_argument("--mod")
    ap.add_argument("--spm")
    a = ap.parse_args()
    if a.one:
        H = run_one(*a.one)
        sys.stdout.buffer.write(json.dumps(H, ensure_ascii=False, default=str).encode("utf-8"))
        return

    game = a.game or os.environ.get("CIV6_GAME_DIR")
    if not game:
        sys.exit("pass --game <Civilization VI install folder> or set CIV6_GAME_DIR")
    configure(game, a.mod, a.spm)
    print("original:", FILES["orig"])
    print("replacement:", FILES["mod"])
    print("includers:", ", ".join(n for n, _, _ in INCLUDERS))
    results = {}
    for variant in VARIANTS:
        for name, inc, mode in INCLUDERS:
            for tag in ("orig", "mod"):
                p = subprocess.run([sys.executable, os.path.abspath(__file__), "--one", name, inc, mode, FILES[tag], variant],
                                   capture_output=True, timeout=600)
                if p.returncode != 0:
                    print("CRASH", variant, name, tag, p.returncode, p.stderr.decode("utf-8", "replace")[-2000:])
                    sys.exit(2)
                results[(variant, name, tag)] = json.loads(p.stdout.decode("utf-8"))

    bad = 0
    report = {}
    for variant in VARIANTS:
        print("\n######## variant:", variant)
        for name, _, mode in INCLUDERS:
            o, m = results[(variant, name, "orig")], results[(variant, name, "mod")]
            print("\n==== %s (%s)   fatal orig=%s mod=%s" % (name, mode, o["fatal"], m["fatal"]))
            rows = []
            for so, sm in zip(o["steps"], m["steps"]):
                same_ui = so["rec"] == sm["rec"]
                same_ok = so["ok"] == sm["ok"]
                expected_diff = (so["name"] == "load missing-mod save")
                known = (variant == "dup_rows_differ" and so["name"] == "open" and mode == "save")
                mark = "same" if (same_ui and same_ok) else (
                    "DIFF (expected: crash fix)" if expected_diff else
                    "DIFF (known: synthetic worst case)" if known else "DIFF")
                if mark == "DIFF":
                    bad += 1
                mc = lambda c: sum(v for k, v in c.items() if k.startswith("Modding."))
                lc = lambda c: c.get("Locale.Compare", 0)
                rows.append((so["name"], mark, mc(so["calls"]), mc(sm["calls"]), lc(so["calls"]), lc(sm["calls"]),
                             so.get("err"), sm.get("err")))
                print("  %-26s %-28s Modding calls %4d -> %-4d  Locale.Compare %5d -> %-5d%s%s" % (
                    so["name"], mark, rows[-1][2], rows[-1][3], rows[-1][4], rows[-1][5],
                    ("  orig error: " + so["err"][:90]) if so.get("err") else "",
                    ("  mod error: " + sm["err"][:90]) if sm.get("err") else ""))
                if mark == "DIFF":
                    for i, (x, y) in enumerate(zip(so["rec"], sm["rec"])):
                        if x != y:
                            print("     first difference at #%d:\n       orig: %s\n       mod:  %s" % (i, x, y))
                            break
                    else:
                        print("     lengths differ: %d vs %d" % (len(so["rec"]), len(sm["rec"])))
            print("  netload orig=%s mod=%s" % (o.get("netload"), m.get("netload")))
            for so, sm in zip(o["steps"], m["steps"]):
                if so["name"] == "load missing-mod save":
                    print("  load missing-mod save, orig tail: %s" % (so["rec"][-3:] if so["rec"] else so["rec"]))
                    print("  load missing-mod save, mod tail:  %s" % (sm["rec"][-3:] if sm["rec"] else sm["rec"]))
            # background frames (ContextPtr update ticks) vs log lines printed during them
            for so, sm in zip(o["steps"], m["steps"]):
                if so["name"] == "ticks":
                    frames, lines = m.get("ticks1") or 0, sm.get("prints", 0)
                    per_frame = frames >= 20 and lines > 10
                    print("  background frames: %s, mod log lines during them: %d%s" % (
                        frames, lines, "   PER-FRAME LOGGING" if per_frame else ""))
                    if per_frame:
                        bad += 1
            acp = [s for s in m.get("prints", []) if "AutoCivPerf" in str(s)]
            print("  mod log lines: %d, e.g.:" % len(acp))
            for s in acp[:3] + [x for x in acp if "verify" in x][:3]:
                print("     ", s)
            report["%s/%s" % (variant, name)] = rows
    print("\nRESULT:", "PASS (only expected/known differences)" if bad == 0 else "FAIL (%d unexpected differences)" % bad)
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(report, f, ensure_ascii=False, indent=1)
    sys.exit(0 if bad == 0 else 1)


if __name__ == "__main__":
    main()
