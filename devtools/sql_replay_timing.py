"""Time each statement of a mod SQL file against a COPY of a gameplay database.

Read-only with respect to the game: the source DB is copied to a temp/scratch path
first, every statement runs inside one transaction that is rolled back at the end.
Because the snapshot already contains the mod's rows, INSERT OR IGNORE statements
mostly no-op, but the SELECT side of INSERT...SELECT, and UPDATE/DELETE scans, cost
about what they cost in game. Use it to locate slow statements, not for absolute totals.

Usage: python sql_replay_timing.py SNAPSHOT.sqlite FILE.sql [--top N] [--copy-to PATH]
"""
import os
import shutil
import sqlite3
import sys
import tempfile
import time


def statements(text):
    buf = []
    line_no = 1
    start = 1
    for ln in text.splitlines(keepends=True):
        if not buf:
            start = line_no
        buf.append(ln)
        line_no += 1
        s = "".join(buf)
        if sqlite3.complete_statement(s):
            if s.strip():
                yield start, s
            buf = []
    if "".join(buf).strip():
        yield start, "".join(buf)


def main():
    args = sys.argv[1:]
    top = 20
    copy_to = None
    if "--top" in args:
        i = args.index("--top"); top = int(args[i + 1]); del args[i:i + 2]
    if "--copy-to" in args:
        i = args.index("--copy-to"); copy_to = args[i + 1]; del args[i:i + 2]
    src, sql = args[0], args[1]
    dst = copy_to or os.path.join(tempfile.gettempdir(), "perf_replay_copy.sqlite")
    shutil.copyfile(src, dst)
    con = sqlite3.connect(dst, isolation_level=None)
    con.execute("PRAGMA foreign_keys=ON")
    con.execute("BEGIN")
    text = open(sql, encoding="utf-8-sig", errors="replace").read()
    rows = []
    t_all = time.perf_counter()
    for ln, st in statements(text):
        t = time.perf_counter()
        err = ""
        try:
            con.execute(st) if st.strip().lower().startswith(("select", "with")) is False else con.execute(st).fetchall()
        except sqlite3.Error as e:
            err = str(e)[:60]
        rows.append((time.perf_counter() - t, ln, " ".join(st.split())[:150], err))
    total = time.perf_counter() - t_all
    con.execute("ROLLBACK")
    con.close()
    os.remove(dst)
    print(f"{len(rows)} statements, total {total:.3f}s (in-game measured time is separate)")
    for dt, ln, st, err in sorted(rows, reverse=True)[:top]:
        print(f"  {dt*1000:9.1f} ms  line {ln:5d}  {st}{'  ERR ' + err if err else ''}")


if __name__ == "__main__":
    main()
