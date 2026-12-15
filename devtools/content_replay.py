"""Offline replay of the gameplay-database part of one Civ6 content update, in the game's order.

What it reproduces (evidence: README.md of this repository):
  * start DB: the boot-time gameplay DB (Cache/DebugGameplay.sqlite saved right after
    "Bootstrapping game content" in a run that never started a game) = what the game reverts to;
    loaded into an in-memory DB like the game (":memory:" in DatabaseDLL / exe strings);
  * connection state: PRAGMA foreign_keys=ON, recursive_triggers=ON, one transaction,
    PRAGMA defer_foreign_keys=ON (exe strings; Modding.log "Ensuring Foreign Key support is
    enabled and set to initially deferred"; Database.log validates FKs once at the end);
  * Make_Hash() = signed ~crc32 (verified against Types.Hash);
  * component and file order: the "Applying Component" / "UpdateDatabase - Loading" lines of the
    chosen Modding.log block (modlog_components.py); only UpdateDatabase components touch this DB;
  * .sql files: statements run one by one, the file stops at the first error (sqlite3_exec);
  * .xml files: Row=INSERT, Replace=INSERT OR REPLACE, Update(Where/Set), Delete(attrs or child
    elements); attribute values verbatim, child-element text trimmed; "" -> NULL, "true"/"false" -> 1/0
    in any column, numeric strings -> numbers; CRLF inside text kept; a row error is logged and the
    next row continues (no gameplay XML errors occur in the HID run, so this is untested);
  * "Updating gameplay database with embedded GameCore data" of the XP2 DLL: --embedded-from copies
    that block (Types rows of kinds COLLECTION/EFFECT/REQUIREMENT(SET) + GameEffects tables) from a
    final DB of an XP2 game (the boot DB only holds the vanilla DLL's block).
Not reproduced: SQLite version (game 3.13.0, Python's sqlite3 here); ImportFiles/Lua/art/text;
"Importing implicit files". Validation: README.md of this repository.

Usage:
  python content_replay.py --log LOGDIR --block N --mods MODS_COPY.sqlite --base BOOT.sqlite
         [--fk deferred|immediate|off] [--pre-sql FILE.sql ...] [--inject COMP_ID:FILE.sql ...]
         [--out FINAL.sqlite] [--csv TIMES.csv] [--errors ERRS.txt] [--eqp-log EQP.txt]
  --pre-sql runs SQL right after BEGIN (simulates a mod component that loads first);
  --inject runs FILE.sql right after component COMP_ID (simulates a later component).
"""
import argparse
import csv
import os
import re
import sqlite3
import sys
import time
import xml.etree.ElementTree as ET
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from modlog_components import components  # noqa: E402
from sql_replay_timing import statements  # noqa: E402


def type_hash(s):
    if s is None:
        return None
    v = (~zlib.crc32(str(s).encode("utf-8"))) & 0xFFFFFFFF
    return v - (1 << 32) if v >= 1 << 31 else v


def read_text(path):
    b = open(path, "rb").read()
    if b.startswith(b"\xef\xbb\xbf"):
        b = b[3:]
    try:
        return b.decode("utf-8")
    except UnicodeDecodeError:
        return b.decode("utf-8", errors="replace")


def parse_xml_lenient(path):
    """ElementTree parse; on a truncated file (e.g. a closing root tag written as an opening one)
    retry with the last unmatched opening root tag turned into a closing one."""
    txt = read_text(path)
    # keep CR characters like the game's parser (ElementTree would normalise CRLF to LF)
    # (only inside text nodes that carry data; whitespace-only segments may be in the prolog)
    txt = re.sub(r">([^<]*\r[^<]*)<",
                 lambda m: ">" + (m.group(1).replace("\r", "&#13;") if m.group(1).strip() else m.group(1)) + "<", txt)
    try:
        return ET.fromstring(txt), None
    except ET.ParseError as e:
        m = re.search(r"<(GameData|GameInfo|Database)>\s*$", txt)
        if m:
            fixed = txt[:m.start()] + f"</{m.group(1)}>"
            try:
                return ET.fromstring(fixed), f"repaired: {e}"
            except ET.ParseError:
                pass
        return None, str(e)


class Replayer:
    def __init__(self, base, fk="deferred", eqp_log=None, embedded_from=None):
        src = sqlite3.connect(f"file:{base}?mode=ro", uri=True)
        self.con = sqlite3.connect(":memory:", isolation_level=None, check_same_thread=False)
        src.backup(self.con)
        src.close()
        self.con.create_function("Make_Hash", 1, type_hash, deterministic=True)
        c = self.con
        if embedded_from:
            self.load_embedded(embedded_from)
        c.execute("PRAGMA foreign_keys = %s" % ("OFF" if fk == "off" else "ON"))
        c.execute("PRAGMA recursive_triggers = ON")
        c.execute("BEGIN")
        if fk == "deferred":
            c.execute("PRAGMA defer_foreign_keys = ON")
        self.fk = fk
        self.colcache = {}
        self.errors = []  # (file, line/row, message, statement)
        self.eqp = open(eqp_log, "w", encoding="utf-8") if eqp_log else None

    EMB_KINDS = ("KIND_COLLECTION", "KIND_EFFECT", "KIND_REQUIREMENT", "KIND_REQUIREMENTSET")

    def load_embedded(self, snap):
        """Emulate "Updating gameplay database with embedded GameCore data" for the XP2 DLL: the
        boot DB holds the VANILLA DLL's block (Types rows of kinds COLLECTION/EFFECT/REQUIREMENT/
        REQUIREMENTSET from the first such rowid to the end, plus GameEffects/GameEffectArguments).
        Replace it by the block found in a final DB of an XP2 game (same rowids: the block starts at
        the same rowid in both, the mods' rows follow it). FKs off during the swap."""
        c = self.con
        c.execute("PRAGMA foreign_keys = OFF")
        s = sqlite3.connect(f"file:{snap}?mode=ro", uri=True)
        q = ",".join("?" * len(self.EMB_KINDS))
        lo = c.execute(f"select min(rowid) from Types where Kind in ({q})", self.EMB_KINDS).fetchone()[0]
        mx = c.execute("select max(rowid) from Types").fetchone()[0]
        assert c.execute(f"select count(*) from Types where rowid>=? and Kind not in ({q})",
                         (lo, *self.EMB_KINDS)).fetchone()[0] == 0, "boot block not at end of Types"
        c.execute("delete from Types where rowid >= ?", (lo,))
        rows = s.execute(f"select rowid, Type, Hash, Kind from Types where rowid >= ? and Kind in ({q}) order by rowid",
                         (lo, *self.EMB_KINDS)).fetchall()
        # contiguous block only
        blk = []
        for r in rows:
            if r[0] != lo + len(blk):
                break
            blk.append(r)
        c.executemany("insert into Types(rowid, Type, Hash, Kind) values (?,?,?,?)", blk)
        for t in ("GameEffectArguments", "GameEffects"):
            c.execute(f'delete from "{t}"')
        for t in ("GameEffects", "GameEffectArguments"):
            cols = [r[1] for r in s.execute(f'pragma table_info("{t}")')]
            data = s.execute(f'select rowid,{",".join(chr(34)+x+chr(34) for x in cols)} from "{t}" order by rowid').fetchall()
            c.executemany(f'insert into "{t}"(rowid,{",".join(chr(34)+x+chr(34) for x in cols)}) values ({",".join("?" * (len(cols)+1))})', data)
        s.close()
        self.embedded_info = (lo, mx, len(blk))

    # ------------------------------------------------------------------ SQL
    def run_sql_text(self, text, label):
        self.colcache.clear()
        n = 0
        for ln, st in statements(text):
            if not st.strip().strip(";").strip():
                continue
            # skip chunks that are only comments
            body = re.sub(r"--[^\n]*", "", st)
            body = re.sub(r"/\*.*?\*/", "", body, flags=re.S).strip().strip(";").strip()
            if not body:
                continue
            st = re.sub(r";(\s*;)+", ";", st)
            n += 1
            if self.eqp is not None:
                self._eqp(st, label, ln)
            try:
                cur = self.con.execute(st)
                if cur.description is not None:
                    cur.fetchall()
            except sqlite3.Error as e:
                self.errors.append((label, ln, str(e), " ".join(st.split())[:200]))
                return n, False
        return n, True

    INS_PREFIX = re.compile(r"^\s*(?:INSERT|REPLACE)\b.*?\bINTO\s+(?:\"[^\"]+\"|'[^']+'|\[[^\]]+\]|\S+?)\s*(\([^)]*\))?\s*(?=SELECT\b|WITH\b|VALUES\b)",
                            re.I | re.S)

    def _eqp(self, st, label, ln):
        """Log the plan of the row-producing part of the statement (FK-check subprograms are left out
        by planning only the SELECT of an INSERT..SELECT; UPDATE/DELETE are planned whole and their
        FK-check lines are mixed in, but their result does not depend on row order)."""
        body = re.sub(r"^(\s*(--[^\n]*\n|/\*.*?\*/))*", "", st, flags=re.S)
        head = body.lstrip().split(None, 1)[0].upper() if body.strip() else ""
        if head not in ("INSERT", "UPDATE", "DELETE", "SELECT", "REPLACE", "WITH"):
            return
        part, kind = body, head
        if head in ("INSERT", "REPLACE"):
            m = self.INS_PREFIX.match(body)
            if not m:
                kind = "INSERT?"
            else:
                part = body[m.end():]
                kind = "INSERT_VALUES" if part.lstrip().upper().startswith("VALUES") else "INSERT_SELECT"
                if kind == "INSERT_VALUES" and not re.search(r"\bSELECT\b", part, re.I):
                    return
        try:
            plan = self.con.execute("EXPLAIN QUERY PLAN " + part).fetchall()
        except sqlite3.Error as e:
            self.eqp.write(f"{label}\t{ln}\t{kind}\tPLANERR {e}\t{' '.join(st.split())[:300]}\n")
            return
        txt = " | ".join(f"{r[0]}/{r[1]}:{r[-1]}" for r in plan)
        self.eqp.write(f"{label}\t{ln}\t{kind}\t{txt}\t{' '.join(st.split())[:300]}\n")

    # ------------------------------------------------------------------ XML
    def cols(self, table):
        t = table.lower()
        if t not in self.colcache:
            info = self.con.execute(f'pragma table_info("{table}")').fetchall()
            self.colcache[t] = {r[1].lower(): (r[2] or "").upper() for r in info}
        return self.colcache[t]

    @staticmethod
    def _fields(el):
        """attributes verbatim (game keeps a trailing space in Type="NAMED_LAKE_MOSVATNET "),
        child-element text trimmed (game trims "<ModifierType>X </ModifierType>")."""
        vals = dict(el.attrib)
        for ch in el:
            vals[ch.tag] = ch.text.strip() if ch.text is not None else ""
        return vals

    NUM_INT = re.compile(r"^[+-]?\d+$")
    NUM_FLT = re.compile(r"^[+-]?(\d+\.\d*|\.\d+)([eE][+-]?\d+)?$")

    def _conv(self, table, col, v):
        """XML value -> bound value. Evidence (diff against the game's final DB): the game trims
        values, binds "" as NULL, "true"/"false" as 1/0 in ANY column (also TEXT ones such as
        ModifierArguments.Value), and numeric strings as numbers (".5" ends up as '0.5' in a TEXT
        column)."""
        if v is None:
            return None
        s = v
        if s == "":
            return None
        ls = s.lower()
        if ls == "true":
            return 1
        if ls == "false":
            return 0
        if self.NUM_INT.match(s):
            try:
                n = int(s)
                if -(1 << 63) <= n < (1 << 63):
                    return n
            except ValueError:
                pass
        if self.NUM_FLT.match(s):
            return float(s)
        return s

    def run_xml(self, path, label):
        root, err = parse_xml_lenient(path)
        if root is None:
            self.errors.append((label, 0, "XML parse: " + err, ""))
            return 0, False
        if err:
            self.errors.append((label, 0, "XML " + err, "(continued)"))
        n = 0
        q = lambda s: '"' + s.replace('"', '""') + '"'
        for tel in root:
            t = tel.tag
            if t == "Table":
                self.errors.append((label, 0, "XML <Table> schema element not supported", ""))
                continue
            if not self.cols(t):
                self.errors.append((label, 0, f"no such table: {t}", ""))
                continue
            for op in tel:
                n += 1
                tag = op.tag
                try:
                    if tag in ("Row", "Replace"):
                        v = self._fields(op)
                        if not v:
                            continue
                        ks = list(v)
                        verb = "insert or replace into" if tag == "Replace" else "insert into"
                        self.con.execute(
                            f"{verb} {q(t)}({','.join(q(k) for k in ks)}) values ({','.join('?' * len(ks))})",
                            [self._conv(t, k, v[k]) for k in ks])
                    elif tag == "Update":
                        w = self._fields(op.find("Where")) if op.find("Where") is not None else {}
                        s = self._fields(op.find("Set")) if op.find("Set") is not None else {}
                        if not s:
                            continue
                        sql = f"update {q(t)} set " + ",".join(f"{q(k)}=?" for k in s)
                        args = [self._conv(t, k, s[k]) for k in s]
                        if w:
                            sql += " where " + " and ".join(f"{q(k)}=?" for k in w)
                            args += [self._conv(t, k, w[k]) for k in w]
                        self.con.execute(sql, args)
                    elif tag == "Delete":
                        w = self._fields(op)
                        if w:
                            self.con.execute(f"delete from {q(t)} where " + " and ".join(f"{q(k)}=?" for k in w),
                                             [self._conv(t, k, w[k]) for k in w])
                        else:
                            self.con.execute(f"delete from {q(t)}")
                    else:
                        self.errors.append((label, n, f"unknown XML op {tag}", ""))
                except sqlite3.Error as e:
                    self.errors.append((label, n, str(e), f"{tag} {t} {dict(op.attrib)}"[:200]))
        return n, True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", required=True)
    ap.add_argument("--block", type=int, required=True)
    ap.add_argument("--mods", required=True)
    ap.add_argument("--base", required=True)
    ap.add_argument("--fk", default="deferred", choices=["deferred", "immediate", "off"])
    ap.add_argument("--pre-sql", nargs="*", default=[])
    ap.add_argument("--inject", nargs="*", default=[])
    ap.add_argument("--out")
    ap.add_argument("--csv")
    ap.add_argument("--errors")
    ap.add_argument("--eqp-log")
    ap.add_argument("--embedded-from", help="final DB of an XP2 game: source of the XP2 DLL's embedded rows")
    ap.add_argument("--stop-after", help="component id: stop after it (debug)")
    a = ap.parse_args()

    comps, markers = components(a.log, a.block, a.mods)
    inject = {}
    for spec in a.inject:
        cid, f = spec.split(":", 1) if not re.match(r"^[A-Za-z]:\\", spec) else (None, spec)
        inject.setdefault(cid, []).append(f)

    r = Replayer(a.base, a.fk, a.eqp_log, a.embedded_from)
    rows = []
    t_all = time.perf_counter()
    for f in a.pre_sql:
        t = time.perf_counter()
        r.run_sql_text(read_text(f), "PRE:" + os.path.basename(f))
        rows.append(("PRE", "PRE", f, "", 0.0, time.perf_counter() - t))
    for c in comps:
        if any(fi["kind"] == "UpdateDatabase" for fi in c["files"]):
            for fi in c["files"]:
                if fi["kind"] != "UpdateDatabase":
                    continue
                ingame = fi["t1"] - fi["t0"]
                label = f"{c['comp']}|{fi['rel']}"
                t = time.perf_counter()
                if fi["path"] is None:
                    r.errors.append((label, 0, "file missing on disk (game: Error Loading)", ""))
                elif fi["path"].lower().endswith(".sql"):
                    r.run_sql_text(read_text(fi["path"]), label)
                elif fi["path"].lower().endswith(".xml"):
                    r.run_xml(fi["path"], label)
                else:
                    r.errors.append((label, 0, "unknown extension", ""))
                rows.append((c["mod"], c["comp"], fi["rel"], fi["path"] or "", ingame, time.perf_counter() - t))
        for f in inject.get(c["comp"], []):
            t = time.perf_counter()
            r.run_sql_text(read_text(f), "INJ:" + os.path.basename(f))
            rows.append(("INJ", c["comp"], f, "", 0.0, time.perf_counter() - t))
        if a.stop_after and c["comp"] == a.stop_after:
            break
    total = time.perf_counter() - t_all

    # end state, like the game's validation step: count FK violations
    t = time.perf_counter()
    viol = r.con.execute("PRAGMA foreign_key_check").fetchall()
    t_check = time.perf_counter() - t
    commit_ok = True
    try:
        r.con.execute("COMMIT")
    except sqlite3.Error as e:
        commit_ok = f"COMMIT failed: {e}"
        r.con.execute("PRAGMA defer_foreign_keys = OFF")
        r.con.execute("PRAGMA foreign_keys = OFF")
        r.con.execute("COMMIT")
    ing = sum(x[4] for x in rows)
    print(f"replay fk={a.fk}: {total:.2f}s offline for {len(rows)} files (in-game sum of same files {ing:.2f}s); "
          f"fk_check {t_check:.2f}s, violations {len(viol)}, commit {commit_ok}; errors {len(r.errors)}")
    if a.csv:
        with open(a.csv, "w", newline="", encoding="utf-8") as fh:
            w = csv.writer(fh)
            w.writerow(["mod", "component", "file", "path", "ingame_s", "offline_s"])
            w.writerows(rows)
    if a.errors:
        with open(a.errors, "w", encoding="utf-8") as fh:
            for e in r.errors:
                fh.write("\t".join(str(x) for x in e) + "\n")
            fh.write(f"# fk violations at end: {len(viol)}\n")
            for v in viol[:200]:
                fh.write(f"# {v}\n")
    if a.out:
        if os.path.exists(a.out):
            os.remove(a.out)
        dst = sqlite3.connect(a.out)
        r.con.backup(dst)
        dst.close()
    if r.eqp:
        r.eqp.close()


if __name__ == "__main__":
    main()
