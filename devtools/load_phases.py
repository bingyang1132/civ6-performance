"""Read-only: table of every load in LoadGameViewState.log (new game or save load), with phase times,
plus Modding.log sub-phases of the content update for each load (matched by order).

Usage: python load_phases.py [LOGDIR ...]     (default: current game Logs folder)

Columns: kind (NEW/LOAD), start, CONFIGURE_CONTENT, NEW_GAME (or UNSERIALIZE), INIT_DONE, StartupGame,
PostLoad, total (Begin -> PostLoad end), and from Modding.log: cfg (config DB rebuild), cmp (target action
list compute/compare/log), dll+revert, apply (components), post (loc cache + debug DB + icons/colors).
"""
import os, re, sys
from datetime import datetime

LOGDIR = os.path.expandvars(r"%LOCALAPPDATA%\Firaxis Games\Sid Meier's Civilization VI\Logs")
TS = re.compile(r"^\s*\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\]\s*(.*)$")
MT = re.compile(r"^\[(\d+\.\d+)\] ?(.*)$")


def loads(path):
    out, cur = [], None
    for line in open(path, encoding="utf-8", errors="replace"):
        m = TS.match(line.rstrip("\n"))
        if not m:
            continue
        t = datetime.strptime(m.group(1), "%Y-%m-%d %H:%M:%S")
        s = m.group(2).strip().lstrip(",")
        if s.startswith("LoadGameViewState::Begin"):
            cur = {"start": t, "kind": "NEW"}
            out.append(cur)
            continue
        if cur is None:
            continue
        if s.startswith("GAMECORE_LOAD_SAVEFILE"):
            cur["kind"] = "LOAD"
        for key in ("CONFIGURE_CONTENT", "GAMECORE_NEW_GAME", "GAMECORE_UNSERIALIZE_GAMESTATE",
                    "GAMECORE_INITIALIZATION_DONE"):
            mm = re.match(key + r" took ([\d.]+) seconds", s)
            if mm:
                cur[key] = float(mm.group(1))
            if s == key + " Begin":
                cur[key + "_b"] = t
            if s == key + " End" and key + "_b" in cur:
                cur[key] = (t - cur[key + "_b"]).total_seconds()
        mm = re.match(r"GameViewState::StartupGame took ([\d.]+)", s)
        if mm:
            cur["StartupGame"] = float(mm.group(1))
        mm = re.match(r"InitializeNewGame took ([\d.]+)", s)
        if mm:
            cur["InitializeNewGame"] = float(mm.group(1))
        mm = re.match(r"PostLoadTime: ([\d.]+)", s)
        if mm:
            cur["PostLoad"] = float(mm.group(1))
            cur["total"] = (t - cur["start"]).total_seconds()
        if s.startswith("LoadGameViewState::End"):
            cur["end"] = t
    return out


def content_updates(path):
    L = []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = MT.match(line.rstrip("\n"))
        if m:
            L.append((float(m.group(1)), m.group(2)))
    ups = []
    last_cfg = None
    for i, (t, s) in enumerate(L):
        if s.startswith("Configuring game content"):
            last_cfg = t
        if s.startswith("Updating game content"):
            u = {"cfg_start": last_cfg, "upd": t}
            for t2, s2 in L[i + 1:]:
                if s2.startswith("Game content needs") or s2.startswith("Game configuration matches"):
                    u.setdefault("decide", t2); u["outcome"] = s2[:40]
                elif s2.startswith("Applying mod components"):
                    u.setdefault("apply", t2)
                elif s2.startswith("Modding Framework - Finished Apply Components"):
                    u.setdefault("applied", t2)
                elif s2.startswith("Successfully reconfigured") or s2.startswith("There were issues"):
                    u["done"] = t2
                    break
            ups.append(u)
    return ups


def main():
    dirs = sys.argv[1:] or [LOGDIR]
    hdr = f"{'kind':4} {'start':19} {'CONFIG':>7} {'NEWGAME/UNSER':>13} {'INIT':>6} {'Startup':>7} {'Post':>5} {'total':>6} | {'cfg':>5} {'cmp':>5} {'dll+rv':>6} {'apply':>6} {'post':>5} outcome"
    for d in dirs:
        p = os.path.join(d, "LoadGameViewState.log")
        if not os.path.exists(p):
            continue
        ls = loads(p)
        ups = content_updates(os.path.join(d, "Modding.log")) if os.path.exists(os.path.join(d, "Modding.log")) else []
        print(f"== {d}: {len(ls)} loads, {len(ups)} content updates in Modding.log")
        print(hdr)
        for i, x in enumerate(ls):
            ng = x.get("GAMECORE_NEW_GAME", x.get("GAMECORE_UNSERIALIZE_GAMESTATE"))
            f = lambda v: f"{v:7.1f}" if isinstance(v, float) else f"{'-':>7}"
            row = (f"{x['kind']:4} {x['start']:%Y-%m-%d %H:%M:%S} {f(x.get('CONFIGURE_CONTENT'))} {f(ng):>13} "
                   f"{f(x.get('GAMECORE_INITIALIZATION_DONE'))[1:]} {f(x.get('StartupGame'))} {f(x.get('PostLoad'))[2:]} {f(x.get('total'))[1:]}")
            if i < len(ups):
                u = ups[i]
                g = lambda a, b: f"{u[b] - u[a]:5.1f}" if u.get(a) and u.get(b) else "    -"
                row += f" | {g('cfg_start', 'upd')} {g('upd', 'decide')} {g('decide', 'apply'):>6} {g('apply', 'applied'):>6} {g('applied', 'done')} {u.get('outcome', '?')}"
            print(row)


if __name__ == "__main__":
    main()
