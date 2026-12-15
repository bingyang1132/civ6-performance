"""Read-only: per-turn and per-player end-turn timings from whatever Civ6 wrote.

Sources (each optional, used when present):
  A  Lua.log ACPERF| lines from devtools/AutoCivPerf_TurnTimer (ms resolution, os.clock):
       wait = UI local_end -> next UI local_begin (pressed End Turn -> own turn playable)
       per player: gameplay pta -> ptd (activation window), per-turn UI event counts
  B  SuperTimerState in *.Civ6Save (Workshop mod 2276345682 "Miguel's SuperTimer" stores unix seconds of
       turn begin "B", local end "E", save "S", load "L" in the game configuration, i.e. in every save):
       wait = E -> next B (seconds), own-turn time = B -> E.  Historic data from saves made long ago.
  C  net_message_debug.log (NetMessageLogs 1): "Game Turn: N", "Player N set TurnActive 0/1" (1 s resolution)
  D  Profile.csv: slow frames with named scopes; totals per scope, and inside the waits found by A/B/C
  E  Game_*_GameCoreProfile.csv (ProfileEnabled 1): summed by turn, generic columns
  F  Saves\\Single\\auto\\AutoSave_NNNN.Civ6Save mtimes (and prev\\): seconds between consecutive autosaves
  G  bytes written per log file, and per turn for CSVs whose first column is a turn number
  H  Autoplay.log lines (count only)

usage: python turn_times.py [--logs DIR] [--saves DIR ...] [--csv OUT.csv] [--top N]
  --logs   a Logs folder or a copy of one (default: the live Logs folder)
  --saves  folders searched for *.Civ6Save (default: Saves\\Single and Saves\\Single\\auto)
Nothing is written except the optional --csv file.
"""
import argparse
import collections
import csv
import datetime as dt
import glob
import os
import re
import statistics

LOGS = os.path.expandvars(r"%LOCALAPPDATA%\Firaxis Games\Sid Meier's Civilization VI\Logs")
SAVES = os.path.expandvars(r"%USERPROFILE%\Documents\My Games\Sid Meier's Civilization VI\Saves\Single")


def stats(xs):
    xs = [x for x in xs if x is not None]
    if not xs:
        return "n=0"
    xs = sorted(xs)
    return "n=%d min=%.2f med=%.2f mean=%.2f max=%.2f" % (len(xs), xs[0], statistics.median(xs), sum(xs) / len(xs), xs[-1])


# ---------------------------------------------------------------------------------------------------------------
# A: ACPERF lines
# ---------------------------------------------------------------------------------------------------------------
def parse_acperf(path):
    evs = []
    if not os.path.exists(path):
        return evs
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            i = line.find("ACPERF|")
            if i < 0:
                continue
            d = {}
            for kv in line[i:].strip().split("|")[1:]:
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    d[k] = v
            try:
                d["t"] = float(d.get("t", "-1"))
                d["turn"] = int(d.get("turn", "-1"))
                d["p"] = int(d.get("p", "-1"))
            except ValueError:
                continue
            evs.append(d)
    return evs


def acperf_report(evs, rows, out):
    if not evs:
        out.append("A  ACPERF (TurnTimer mod): no lines")
        return []
    waits = []
    pending = None
    for e in evs:
        if e.get("ctx") == "ui" and e["ev"] in ("loadscreen_close", "ui_loaded"):
            pending = None                       # a reload breaks the chain
        if e.get("ctx") == "ui" and e["ev"] == "local_end":
            pending = e
        elif e.get("ctx") == "ui" and e["ev"] == "local_begin" and pending is not None:
            w = e["t"] - pending["t"]
            waits.append((e["turn"], pending["t"], e["t"], w))
            rows.append({"source": "A_acperf", "turn": e["turn"], "player": -1, "metric": "wait_s", "value": round(w, 3)})
            pending = None
    out.append("A  ACPERF waits (End Turn -> own turn playable, s): " + stats([w[3] for w in waits]))
    out.append("     phases: [end->gp TurnEnd] [TurnEnd->TurnBegin] [TurnBegin->local pta = other players] [local pta->UI local_begin]")
    for turn, t0, t1, w in waits:
        inside = [e for e in evs if e.get("ctx") == "gp" and t0 <= e["t"] <= t1]
        te = next((e["t"] for e in inside if e["ev"] == "turn_end"), None)
        tb = next((e["t"] for e in inside if e["ev"] == "turn_begin"), None)
        lp = next((e["t"] for e in reversed(inside) if e["ev"] == "pta"), None)
        ph = []
        for a, b in ((t0, te), (te, tb), (tb, lp), (lp, t1)):
            ph.append("%7.2f" % (b - a) if a is not None and b is not None else "      ?")
        out.append("     turn %4d  wait %8.3f s   phases %s" % (turn, w, " ".join(ph)))
        for i, name in enumerate(("phase_end_to_turnend_s", "phase_turnend_to_turnbegin_s", "phase_other_players_s",
                                  "phase_local_activation_to_playable_s")):
            try:
                rows.append({"source": "A_acperf", "turn": turn, "player": -1, "metric": name, "value": float(ph[i])})
            except ValueError:
                pass
    # per-player activation windows (gameplay context)
    open_ = {}
    per_player = collections.defaultdict(list)
    per_turn_sum = collections.defaultdict(float)
    for e in evs:
        if e.get("ctx") != "gp":
            continue
        if e["ev"] == "pta":
            open_[e["p"]] = e
        elif e["ev"] == "ptd" and e["p"] in open_:
            s = open_.pop(e["p"])
            d = e["t"] - s["t"]
            per_player[e["p"]].append(d)
            per_turn_sum[s["turn"]] += d
            rows.append({"source": "A_acperf", "turn": s["turn"], "player": e["p"], "metric": "active_s", "value": round(d, 3)})
    if per_player:
        out.append("   per-player activation windows (pta -> ptd, s; the local player's window includes your own play time):")
        for p, xs in sorted(per_player.items(), key=lambda kv: -sum(kv[1])):
            out.append("     player %3d  total %8.2f  %s" % (p, sum(xs), stats(xs)))
    # between-turn processing: gp turn_end -> gp turn_begin
    last_end = None
    gaps = []
    for e in evs:
        if e.get("ctx") == "gp" and e["ev"] == "turn_end":
            last_end = e
        elif e.get("ctx") == "gp" and e["ev"] == "turn_begin" and last_end is not None:
            gaps.append(e["t"] - last_end["t"])
            rows.append({"source": "A_acperf", "turn": e["turn"], "player": -1, "metric": "turn_end_to_begin_s",
                         "value": round(e["t"] - last_end["t"], 3)})
            last_end = None
    if gaps:
        out.append("   gameplay TurnEnd -> TurnBegin (between-turn processing, s): " + stats(gaps))
    counts = [e for e in evs if e["ev"] == "counts"]
    if counts:
        keys = [k for k in counts[0] if k not in ("v", "ctx", "ev", "t", "turn", "p")]
        out.append("   UI event counts per turn (mean over %d turns): " % len(counts) +
                   ", ".join("%s=%.0f" % (k, sum(int(c.get(k, 0)) for c in counts) / len(counts)) for k in keys))
    return [(t0, t1) for _, t0, t1, _ in waits]


# ---------------------------------------------------------------------------------------------------------------
# B: SuperTimerState in saves
# ---------------------------------------------------------------------------------------------------------------
ST_RE = re.compile(rb"(?:\d{9,11} \d+ [BELS]\|){2,}")


def supertimer_events(save_dirs):
    seen = {}
    files = []
    for d in save_dirs:
        files += glob.glob(os.path.join(d, "*.Civ6Save"))
    for fn in files:
        try:
            data = open(fn, "rb").read()
        except OSError:
            continue
        for m in ST_RE.finditer(data):
            for item in m.group().decode("ascii").strip("|").split("|"):
                a, b, c = item.split()
                seen[(int(a), c, int(b))] = os.path.basename(fn)
    return sorted(seen)


def supertimer_report(evs, rows, out):
    if not evs:
        out.append("B  SuperTimer (saves): no SuperTimerState found")
        return []
    waits, own = [], []
    pend_e, last_b = None, None
    windows = []
    for t, c, turn in evs:
        if c == "L":
            pend_e, last_b = None, None
        elif c == "E":
            if last_b is not None:
                own.append((last_b[1], t - last_b[0]))
            pend_e, last_b = t, None
        elif c == "B":
            if pend_e is not None:
                waits.append((turn, t - pend_e))
                windows.append((pend_e, t))
                rows.append({"source": "B_supertimer", "turn": turn, "player": -1, "metric": "wait_s", "value": t - pend_e})
            pend_e, last_b = None, (t, turn)
    out.append("B  SuperTimer waits (local End Turn -> next TurnBegin, whole seconds): " + stats([w for _, w in waits]))
    if waits:
        t0 = dt.datetime.fromtimestamp(evs[0][0]).strftime("%Y-%m-%d")
        t1 = dt.datetime.fromtimestamp(evs[-1][0]).strftime("%Y-%m-%d")
        out.append("   %d events from saves, %s .. %s" % (len(evs), t0, t1))
        # split into games: a new game (or an older save reloaded) starts when the turn number goes down
        games, cur, last = [], [], 0
        for turn, w in waits:
            if turn < last and cur:
                games.append(cur)
                cur = []
            cur.append((turn, w))
            last = turn
        if cur:
            games.append(cur)
        for gi, g in enumerate(games, 1):
            out.append("   game/segment %d: turns %d-%d  %s" % (gi, g[0][0], g[-1][0], stats([w for _, w in g])))
            buckets = collections.OrderedDict()
            for turn, w in g:
                buckets.setdefault((turn - 1) // 10, []).append(w)
            for k, xs in buckets.items():
                out.append("     turns %3d-%3d  %s" % (k * 10 + 1, k * 10 + 10, stats(xs)))
            out.append("     per turn: " + " ".join("%d:%d" % (t, w) for t, w in g))
    return windows


# ---------------------------------------------------------------------------------------------------------------
# C: net_message_debug.log
# ---------------------------------------------------------------------------------------------------------------
TS_RE = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\]\s*(.*)$")


def parse_ts(s):
    return dt.datetime.strptime(s, "%Y-%m-%d %H:%M:%S").timestamp()


def netlog_report(path, rows, out):
    if not os.path.exists(path):
        out.append("C  net_message_debug.log: missing")
        return []
    turns, active = [], collections.defaultdict(list)
    open_ = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = TS_RE.match(line.rstrip("\n"))
            if not m:
                continue
            t, msg = parse_ts(m.group(1)), m.group(2)
            mt = re.match(r"Game Turn: (\d+)", msg)
            if mt:
                turns.append((int(mt.group(1)), t))
                continue
            ma = re.match(r"Player (\d+) set TurnActive (\d)", msg)
            if ma:
                p, on = int(ma.group(1)), ma.group(2) == "1"
                if on:
                    open_[p] = t
                elif p in open_:
                    active[p].append(t - open_.pop(p))
    out.append("C  net_message_debug.log: %d 'Game Turn' lines, players with closed TurnActive windows: %d" % (len(turns), len(active)))
    for (n0, t0), (n1, t1) in zip(turns, turns[1:]):
        if n1 == n0 + 1:
            rows.append({"source": "C_netlog", "turn": n1, "player": -1, "metric": "turn_to_turn_s", "value": t1 - t0})
    tt = [t1 - t0 for (n0, t0), (n1, t1) in zip(turns, turns[1:]) if n1 == n0 + 1]
    if tt:
        out.append("   Game Turn -> next Game Turn (s, includes own play time): " + stats(tt))
    for p, xs in sorted(active.items(), key=lambda kv: -sum(kv[1]))[:12]:
        out.append("     player %3d active %s" % (p, stats(xs)))
    return []


# ---------------------------------------------------------------------------------------------------------------
# D: Profile.csv
# ---------------------------------------------------------------------------------------------------------------
PROF_RE = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\]\t,(\s*)(.+?), ([\d.]+) ms\s*$")


def profile_report(path, windows_unix, top, out):
    if not os.path.exists(path):
        out.append("D  Profile.csv: missing")
        return
    allsc = collections.defaultdict(list)
    inwin = collections.defaultdict(list)
    frames = 0
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if "FRAME:" in line:
                frames += 1
                continue
            m = PROF_RE.match(line.rstrip("\n"))
            if not m:
                continue
            t, name, ms = parse_ts(m.group(1)), m.group(3).strip(), float(m.group(4))
            allsc[name].append(ms)
            if any(a - 1 <= t <= b + 1 for a, b in windows_unix):
                inwin[name].append(ms)
    out.append("D  Profile.csv: %d slow frames, %d named scopes" % (frames, len(allsc)))
    for title, d in (("all slow frames", allsc), ("inside End-Turn waits", inwin)):
        if not d:
            out.append("   %s: none" % title)
            continue
        out.append("   %s, top %d scopes by total ms (nested scopes double-count):" % (title, top))
        for name, xs in sorted(d.items(), key=lambda kv: -sum(kv[1]))[:top]:
            out.append("     %10.1f ms  n=%-5d max %8.1f  %s" % (sum(xs), len(xs), max(xs), name))


# ---------------------------------------------------------------------------------------------------------------
# E: GameCoreProfile
# ---------------------------------------------------------------------------------------------------------------
def gcprofile_report(logdir, rows, out):
    files = sorted(glob.glob(os.path.join(logdir, "Game_*_GameCoreProfile.csv")))
    if not files:
        out.append("E  Game_*_GameCoreProfile.csv: none (needs ProfileEnabled 1)")
        return
    for fn in files:
        with open(fn, encoding="utf-8", errors="replace") as f:
            rdr = csv.reader(f)
            head = [h.strip() for h in next(rdr, [])]
            body = [r for r in rdr if r]
        out.append("E  %s: %d rows, columns %s" % (os.path.basename(fn), len(body), head[:12]))
        lower = [h.lower() for h in head]
        if "turn" in lower and "time" in lower:
            ti, vi = lower.index("turn"), lower.index("time")
            per = collections.defaultdict(float)
            for r in body:
                try:
                    per[int(float(r[ti]))] += float(r[vi])
                except (ValueError, IndexError):
                    pass
            for turn, v in sorted(per.items()):
                rows.append({"source": "E_gcprofile", "turn": turn, "player": -1, "metric": "time_sum", "value": round(v, 3)})
            out.append("   time summed per turn: " + stats(list(per.values())))
            nm = next((i for i, h in enumerate(lower) if h not in ("game", "turn", "time")), None)
            if nm is not None:
                per_name = collections.defaultdict(float)
                for r in body:
                    try:
                        per_name[r[nm].strip()] += float(r[vi])
                    except (ValueError, IndexError):
                        pass
                for k, v in sorted(per_name.items(), key=lambda kv: -kv[1])[:15]:
                    out.append("     %12.3f  %s" % (v, k))


# ---------------------------------------------------------------------------------------------------------------
# F: autosave mtimes
# ---------------------------------------------------------------------------------------------------------------
def autosave_report(save_dirs, rows, out):
    items = []
    for d in save_dirs:
        for sub in ("", "prev"):
            for fn in glob.glob(os.path.join(d, sub, "AutoSave_*.Civ6Save")):
                m = re.search(r"AutoSave_(\d+)", fn)
                if m:
                    items.append((os.path.getmtime(fn), int(m.group(1)), os.path.getsize(fn), fn))
    items = sorted(set(items))
    if len(items) < 2:
        out.append("F  autosaves: %d file(s), need 2+ consecutive turns" % len(items))
        return
    deltas = []
    for (t0, n0, s0, _), (t1, n1, s1, _) in zip(items, items[1:]):
        if n1 == n0 + 1:
            deltas.append(t1 - t0)
            rows.append({"source": "F_autosave", "turn": n1, "player": -1, "metric": "autosave_to_autosave_s", "value": round(t1 - t0, 1)})
    out.append("F  autosaves: %d files; consecutive-turn mtime deltas (s, include own play time): %s" % (len(items), stats(deltas)))
    out.append("   sizes: " + stats([s / 1e6 for _, _, s, _ in items]) + " MB")


# ---------------------------------------------------------------------------------------------------------------
# G: log bytes
# ---------------------------------------------------------------------------------------------------------------
def logbytes_report(logdir, top, out):
    files = [(os.path.getsize(f), f) for f in glob.glob(os.path.join(logdir, "*")) if os.path.isfile(f)]
    total = sum(s for s, _ in files)
    out.append("G  log folder %s: %d files, %.1f MB" % (logdir, len(files), total / 1e6))
    for s, f in sorted(files, reverse=True)[:top]:
        nm = os.path.basename(f)
        per_turn = ""
        if nm.endswith(".csv"):
            byturn = collections.Counter()
            with open(f, "rb") as fh:
                head = fh.readline()
                if re.match(rb"\s*(Game )?Turn", head, re.I):
                    for line in fh:
                        m = re.match(rb"\s*(\d+)\s*,", line)
                        if m:
                            byturn[int(m.group(1))] += len(line)
            if byturn:
                per_turn = "  per turn: " + " ".join("%d:%.0fKB" % (t, b / 1e3) for t, b in sorted(byturn.items())[:12])
        out.append("     %9.1f KB  %s%s" % (s / 1e3, nm, per_turn))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--logs", default=LOGS)
    ap.add_argument("--saves", nargs="*", default=[SAVES, os.path.join(SAVES, "auto")])
    ap.add_argument("--csv")
    ap.add_argument("--top", type=int, default=15)
    a = ap.parse_args()
    rows, out = [], []
    windows_clock = acperf_report(parse_acperf(os.path.join(a.logs, "Lua.log")), rows, out)
    windows_unix = supertimer_report(supertimer_events(a.saves), rows, out)
    netlog_report(os.path.join(a.logs, "net_message_debug.log"), rows, out)
    # ACPERF windows are os.clock seconds; Profile.csv is wall time.  Anchor them via loadscreen_close unix if present.
    evs = parse_acperf(os.path.join(a.logs, "Lua.log"))
    anchor = next((e for e in evs if e["ev"] == "loadscreen_close" and e.get("unix", "na").isdigit()), None)
    wins = list(windows_unix)
    if anchor is not None:
        off = int(anchor["unix"]) - anchor["t"]
        wins += [(t0 + off, t1 + off) for t0, t1 in windows_clock]
    profile_report(os.path.join(a.logs, "Profile.csv"), wins, a.top, out)
    gcprofile_report(a.logs, rows, out)
    autosave_report(a.saves, rows, out)
    logbytes_report(a.logs, a.top, out)
    hp = os.path.join(a.logs, "Autoplay.log")
    out.append("H  Autoplay.log: " + (("%d lines" % sum(1 for _ in open(hp, errors="replace"))) if os.path.exists(hp) else "missing"))
    print("\n".join(out))
    if a.csv:
        with open(a.csv, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=["source", "turn", "player", "metric", "value"])
            w.writeheader()
            w.writerows(rows)
        print("wrote %d rows to %s" % (len(rows), a.csv))


if __name__ == "__main__":
    main()
