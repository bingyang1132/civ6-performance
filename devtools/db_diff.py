"""Read-only: compare two SQLite databases table by table, row for row.

Default mode compares rows in rowid order including the rowid (GameInfo Index = position in rowid
order, so a changed rowid order is a gameplay-visible difference). --set compares as multisets
(ignores rowid / order) to separate "different content" from "same content, different order".
Also compares the schema (tables, columns, triggers, views; indexes listed separately).

Usage: python db_diff.py A.sqlite B.sqlite [--set] [--max N] [--ignore-index-prefix PREFIX]
Exit code 0 = identical (for the chosen mode), 1 = differences.
"""
import sqlite3
import sys
from collections import Counter


def open_ro(p):
    return sqlite3.connect(f"file:{p}?mode=ro", uri=True)


def schema(c, ignore_prefix):
    out = {}
    for ty, name, tbl, sql in c.execute("select type, name, tbl_name, sql from sqlite_master"):
        if name.startswith("sqlite_autoindex"):
            continue
        if ty == "index" and ignore_prefix and name.startswith(ignore_prefix):
            continue
        out[(ty, name)] = " ".join((sql or "").split())
    return out


def has_rowid(c, t):
    try:
        c.execute(f'select rowid from "{t}" limit 1').fetchall()
        return True
    except sqlite3.Error:
        return False


def main():
    args = sys.argv[1:]
    as_set = "--set" in args
    mx = 10
    ign = None
    if "--max" in args:
        i = args.index("--max"); mx = int(args[i + 1]); del args[i:i + 2]
    if "--ignore-index-prefix" in args:
        i = args.index("--ignore-index-prefix"); ign = args[i + 1]; del args[i:i + 2]
    args = [x for x in args if x != "--set"]
    A, B = open_ro(args[0]), open_ro(args[1])
    sa, sb = schema(A, ign), schema(B, ign)
    ndiff = 0
    for k in sorted(set(sa) | set(sb)):
        if sa.get(k) != sb.get(k):
            ndiff += 1
            if ndiff <= mx:
                print(f"SCHEMA {k}: A={'missing' if k not in sa else sa[k][:150]} | B={'missing' if k not in sb else sb[k][:150]}")
    tables = sorted({k[1] for k in sa if k[0] == "table"} & {k[1] for k in sb if k[0] == "table"})
    tdiff = 0
    total_rows = 0
    for t in tables:
        ca = [r[1] for r in A.execute(f'pragma table_info("{t}")')]
        cb = [r[1] for r in B.execute(f'pragma table_info("{t}")')]
        cols = [x for x in ca if x in cb]
        sel = ",".join(f'"{x}"' for x in cols)
        rid = has_rowid(A, t) and has_rowid(B, t) and not as_set
        q = f'select {"rowid," if rid else ""}{sel} from "{t}"' + (" order by rowid" if rid else "")
        ra = A.execute(q).fetchall()
        rb = B.execute(q).fetchall()
        total_rows += len(ra)
        if as_set or not rid:
            same = Counter(ra) == Counter(rb)
        else:
            same = ra == rb
        if not same:
            tdiff += 1
            ca_, cb_ = Counter(ra), Counter(rb)
            onlya = list((ca_ - cb_).elements())
            onlyb = list((cb_ - ca_).elements())
            print(f"TABLE {t}: A {len(ra)} rows, B {len(rb)} rows; only-A {len(onlya)}, only-B {len(onlyb)}"
                  + ("" if onlya or onlyb else " (same rows, different rowid/order)"))
            for r in onlya[:mx]:
                print(f"    A: {r}"[:300])
            for r in onlyb[:mx]:
                print(f"    B: {r}"[:300])
    print(f"== {len(tables)} common tables, {total_rows} rows in A; tables differing: {tdiff}; schema diffs: {ndiff}"
          f" ({'multiset' if as_set else 'rowid-ordered'} comparison)")
    sys.exit(1 if tdiff or ndiff else 0)


if __name__ == "__main__":
    main()
