#!/usr/bin/env python3
"""VALORANT asset index: SQLite built from `Extract.exe index`, plus query commands.

Build (reads the paks once, about the time of one long export):
    tools/skins/extract/Extract.exe index assets-local/index
    python tools/asset_index/assetdb.py build

Query (all commands take --json for machine output):
    python tools/asset_index/assetdb.py find kuronami vandal
    python tools/asset_index/assetdb.py skin kuronami vandal
    python tools/asset_index/assetdb.py assets kuronami vandal --kind particle
    python tools/asset_index/assetdb.py deps /Game/.../FXC_AK_Ninja_Equip [--depth 2]
    python tools/asset_index/assetdb.py rdeps /Game/.../Ninja_Crystal_Smoke_MSK
    python tools/asset_index/assetdb.py search "Ninja.*Shuriken"
    python tools/asset_index/assetdb.py plan kuronami vandal

Paths are UE package names (/Game/...), the form FModel JSON references use. `plan` prints the
Extract.exe regex that exports everything a skin reaches; `plan --out f.txt` writes it to a file for
`Extract.exe export @f.txt <dir>`, since it is longer than a Windows command line allows. Riot data
stays in assets-local.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sqlite3
import sys
from collections import Counter
from pathlib import Path
from typing import Any, Iterable

REPO = Path(__file__).resolve().parents[2]

KINDS: dict[str, tuple[str, ...]] = {
    "particle": ("ParticleSystem", "NiagaraSystem", "NiagaraEmitter"),
    "fxc": (),  # blueprints named FXC_*
    "mesh": ("StaticMesh", "SkeletalMesh"),
    "skeleton": ("Skeleton", "PhysicsAsset"),
    "anim": ("AnimSequence", "AnimMontage", "BlendSpace", "BlendSpace1D", "AimOffsetBlendSpace"),
    "material": ("Material", "MaterialInstanceConstant", "MaterialFunction", "MaterialFunctionInstance",
                 "MaterialParameterCollection"),
    "texture": ("Texture2D", "TextureCube", "Texture2DArray", "VolumeTexture"),
    "curve": ("CurveFloat", "CurveLinearColor", "CurveVector"),
    "sound": ("AkAudioEvent",),
    "blueprint": ("BlueprintGeneratedClass", "AnimBlueprintGeneratedClass", "WidgetBlueprintGeneratedClass"),
}


def kind_of(name: str, cls: str | None) -> str:
    short = name.rsplit("/", 1)[-1]
    if short.upper().startswith("FXC_"):
        return "fxc"
    for kind, classes in KINDS.items():
        if cls in classes:
            return kind
    return "other" if cls else "unread"


def norm_pkg(name: str) -> str:
    """Undo Git Bash path conversion (/Game/X arrives as C:/Program Files/Git/Game/X)."""
    match = re.match(r"^[A-Za-z]:[\/].*?[\/]Git(?=[\/](?:Game|Engine)[\/])", name)
    return name[match.end():].replace("\\", "/") if match else name


def assets_dir() -> Path:
    env = os.environ.get("AIMVAL_ASSETS")
    return Path(env).resolve() if env else REPO / "assets-local"


def default_db() -> Path:
    return assets_dir() / "index" / "valorant.sqlite"


SCHEMA = """
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE packages(name TEXT PRIMARY KEY COLLATE NOCASE, path TEXT, cls TEXT, classes TEXT, kind TEXT);
CREATE TABLE skins(name TEXT PRIMARY KEY COLLATE NOCASE, codename TEXT, root TEXT, weapon TEXT,
    equippable TEXT, display TEXT, ui_data TEXT, default_chroma TEXT);
CREATE TABLE levels(skin TEXT, level TEXT, idx INTEGER, display TEXT, item TEXT, refs TEXT);
CREATE TABLE chromas(skin TEXT, chroma TEXT, display TEXT, swatch TEXT, blueprint TEXT, overrides TEXT,
    refs TEXT);
CREATE TABLE refs(src TEXT COLLATE NOCASE, dst TEXT COLLATE NOCASE, kind TEXT);
CREATE TABLE reach(skin TEXT COLLATE NOCASE, pkg TEXT COLLATE NOCASE, depth INTEGER, via TEXT);
"""

INDEXES = """
CREATE INDEX refs_src ON refs(src);
CREATE INDEX refs_dst ON refs(dst);
CREATE INDEX reach_skin ON reach(skin);
CREATE INDEX reach_pkg ON reach(pkg);
CREATE INDEX skins_codename ON skins(codename COLLATE NOCASE);
"""


def build(ndjson: Path, db: Path) -> int:
    tmp = db.with_suffix(".tmp")
    if tmp.exists():
        tmp.unlink()
    db.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(tmp)
    con.executescript(SCHEMA)
    counts: Counter[str] = Counter()
    nodes: dict[str, tuple[str | None, list[str]]] = {}
    batch: dict[str, list[tuple[Any, ...]]] = {"refs": [], "reach": [], "packages": []}

    def flush(table: str, sql: str) -> None:
        if batch[table]:
            con.executemany(sql, batch[table])
            batch[table].clear()

    with ndjson.open(encoding="utf-8") as handle:
        for line in handle:
            rec = json.loads(line)
            t = rec["t"]
            counts[t] += 1
            if t == "meta":
                for key in ("version", "files", "packages", "built"):
                    con.execute("INSERT INTO meta VALUES(?,?)", (key, str(rec.get(key))))
            elif t == "pkg":
                batch["packages"].append((rec["name"], rec["path"]))
                if len(batch["packages"]) >= 50000:
                    flush("packages", "INSERT OR IGNORE INTO packages(name,path) VALUES(?,?)")
            elif t == "node":
                nodes[rec["name"]] = (rec.get("main"), rec.get("classes") or [])
            elif t == "ref":
                batch["refs"].append((rec["from"], rec["to"], rec["kind"]))
                if len(batch["refs"]) >= 50000:
                    flush("refs", "INSERT INTO refs VALUES(?,?,?)")
            elif t == "reach":
                batch["reach"].append((rec["skin"], rec["to"], rec["depth"], rec.get("via")))
                if len(batch["reach"]) >= 50000:
                    flush("reach", "INSERT INTO reach VALUES(?,?,?,?)")
            elif t == "skin":
                con.execute("INSERT OR REPLACE INTO skins VALUES(?,?,?,?,?,?,?,?)", (
                    rec["name"], rec["codename"], rec["root"], rec.get("weapon"), rec.get("equippable"),
                    rec.get("display"), rec.get("uiData"), rec.get("defaultChroma")))
            elif t == "level":
                con.execute("INSERT INTO levels VALUES(?,?,?,?,?,?)", (
                    rec["skin"], rec["level"], rec["index"], rec.get("display"), rec.get("item"),
                    json.dumps(rec.get("refs") or [])))
            elif t == "chroma":
                con.execute("INSERT INTO chromas VALUES(?,?,?,?,?,?,?)", (
                    rec["skin"], rec["chroma"], rec.get("display"), rec.get("swatch"), rec.get("blueprint"),
                    json.dumps(rec.get("overrides") or {}), json.dumps(rec.get("refs") or [])))
            elif t == "done":
                con.execute("INSERT INTO meta VALUES('complete','1')")
    flush("packages", "INSERT OR IGNORE INTO packages(name,path) VALUES(?,?)")
    flush("refs", "INSERT INTO refs VALUES(?,?,?)")
    flush("reach", "INSERT INTO reach VALUES(?,?,?,?)")
    con.executemany("UPDATE packages SET cls=?, classes=? WHERE name=?",
                    [(main, json.dumps(classes), name) for name, (main, classes) in nodes.items()])
    rows = con.execute("SELECT name, cls FROM packages").fetchall()
    con.executemany("UPDATE packages SET kind=? WHERE name=?", [(kind_of(n, c), n) for n, c in rows])
    con.executescript(INDEXES)
    con.commit()
    con.close()
    if "done" not in counts:
        print(f"warning: {ndjson} has no done record; the index run did not finish", file=sys.stderr)
    tmp.replace(db)
    print(f"built {db}: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))
    return 0


class Db:
    def __init__(self, path: Path):
        if not path.exists():
            raise SystemExit(f"no index at {path}; run Extract.exe index then assetdb.py build")
        self.con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
        self.con.row_factory = sqlite3.Row

    def meta(self) -> dict[str, str]:
        return {r["key"]: r["value"] for r in self.con.execute("SELECT key, value FROM meta")}

    def find_skins(self, query: str, limit: int = 20) -> list[sqlite3.Row]:
        """Every token must hit display, codename, weapon or root. Exact codename ranks first."""
        tokens = [t for t in re.split(r"\s+", query.strip().lower()) if t]
        if not tokens:
            return []
        clauses, args = [], []
        for token in tokens:
            clauses.append("(lower(display) LIKE ? OR lower(codename) LIKE ? OR lower(weapon) LIKE ?"
                           " OR lower(root) LIKE ?)")
            args += [f"%{token}%"] * 4
        rows = self.con.execute(f"SELECT * FROM skins WHERE {' AND '.join(clauses)}", args).fetchall()
        q = query.strip().lower()

        def rank(row: sqlite3.Row) -> tuple[int, int, str]:
            display = (row["display"] or "").lower()
            exact = 0 if display == q or row["codename"].lower() == q else 1
            return exact, len(display), display

        return sorted(rows, key=rank)[:limit]

    def one_skin(self, query: str) -> sqlite3.Row:
        query = norm_pkg(query)
        if query.startswith("/"):
            row = self.con.execute("SELECT * FROM skins WHERE name=? OR root=?", (query, query)).fetchone()
            if row:
                return row
        rows = self.find_skins(query, 10)
        if not rows:
            raise SystemExit(f"no skin matches {query!r}; try `find` with fewer words")
        best = rows[0]
        exact = (best["display"] or "").lower() == query.strip().lower()
        if len(rows) > 1 and not exact:
            names = "; ".join(f"{r['display']} ({r['codename']}, {r['weapon']})" for r in rows[:6])
            print(f"note: {len(rows)} skins match, using {best['display']}. Others: {names}", file=sys.stderr)
        return best

    def skin_card(self, skin: sqlite3.Row) -> dict[str, Any]:
        name = skin["name"]
        levels = [dict(idx=r["idx"], display=r["display"], item=(r["item"] or "").split("::")[-1] or None,
                       level=r["level"])
                  for r in self.con.execute("SELECT * FROM levels WHERE skin=? ORDER BY idx", (name,))]
        chromas = [dict(display=r["display"], chroma=r["chroma"], blueprint=r["blueprint"],
                        swatch=r["swatch"], overrides=json.loads(r["overrides"] or "{}"))
                   for r in self.con.execute("SELECT * FROM chromas WHERE skin=?", (name,))]
        reach = self.reach(name)
        by_kind: dict[str, list[str]] = {}
        for row in reach:
            by_kind.setdefault(row["kind"] or "unread", []).append(row["pkg"])
        root = skin["root"]
        family = [r["name"] for r in self.con.execute(
            "SELECT name, display, weapon FROM skins WHERE codename=? COLLATE NOCASE AND name<>?",
            (skin["codename"], name))]
        own = lambda pkgs: [p for p in pkgs if p.lower().startswith(root.lower() + "/")]  # noqa: E731
        return {
            "display": skin["display"], "codename": skin["codename"], "weapon": skin["weapon"],
            "root": root, "primaryAsset": name, "equippable": skin["equippable"],
            "levels": levels, "chromas": chromas,
            "counts": {k: len(v) for k, v in sorted(by_kind.items())},
            "fxc": sorted(by_kind.get("fxc", [])),
            "particles": sorted(by_kind.get("particle", [])),
            "meshes": sorted(by_kind.get("mesh", [])),
            "montages": sorted(p for p in by_kind.get("anim", []) if "montage" in p.lower()),
            "animations": sorted(own(by_kind.get("anim", []))),
            "sounds": sorted(by_kind.get("sound", [])),
            "familySkins": family,
            "index": self.meta().get("version"),
        }

    def reach(self, skin: str, kind: str | None = None) -> list[sqlite3.Row]:
        sql = ("SELECT r.pkg, r.depth, r.via, p.cls, p.kind FROM reach r LEFT JOIN packages p ON p.name=r.pkg"
               " WHERE r.skin=?")
        args: list[Any] = [skin]
        if kind:
            sql += " AND p.kind=?"
            args.append(kind)
        return self.con.execute(sql + " ORDER BY r.pkg", args).fetchall()

    def deps(self, pkg: str, depth: int = 1, reverse: bool = False) -> list[dict[str, Any]]:
        col_from, col_to = ("dst", "src") if reverse else ("src", "dst")
        pkg = norm_pkg(pkg)
        seen = {pkg.lower()}
        frontier = [pkg]
        out: list[dict[str, Any]] = []
        for level in range(1, depth + 1):
            nxt = []
            for node in frontier:
                for r in self.con.execute(
                        f"SELECT r.{col_to} AS pkg, r.kind AS ref, p.cls, p.kind FROM refs r"
                        f" LEFT JOIN packages p ON p.name=r.{col_to} WHERE r.{col_from}=?", (node,)):
                    if r["pkg"].lower() in seen:
                        continue
                    seen.add(r["pkg"].lower())
                    out.append(dict(pkg=r["pkg"], ref=r["ref"], cls=r["cls"], kind=r["kind"], depth=level,
                                    via=node))
                    nxt.append(r["pkg"])
            frontier = nxt
        return out

    def search(self, pattern: str, limit: int = 200) -> list[sqlite3.Row]:
        rx = re.compile(pattern, re.IGNORECASE)
        self.con.create_function("rx", 1, lambda s: 1 if s and rx.search(s) else 0)
        return self.con.execute("SELECT name, cls, kind FROM packages WHERE rx(name) LIMIT ?",
                                (limit,)).fetchall()

    def plan(self, skin: sqlite3.Row) -> dict[str, Any]:
        pkgs = [r["pkg"] for r in self.reach(skin["name"]) if r["pkg"].startswith("/Game/")]
        files = [p.replace("/Game/", "ShooterGame/Content/", 1) for p in pkgs]
        folders = sorted({f.rsplit("/", 1)[0] + "/" for f in files})
        # Folders fully inside the skin root collapse to the root; others list their packages.
        root = skin["root"].replace("/Game/", "ShooterGame/Content/", 1) + "/"
        parts = [re.escape(root)]
        parts += sorted(re.escape(f) + "(\\.|$)" for f in files if not f.startswith(root))
        return {"skin": skin["display"], "packages": len(files), "folders": len(folders),
                "regex": "^(" + "|".join(parts) + ")"}


def emit(data: Any, as_json: bool) -> None:
    if as_json:
        print(json.dumps(data, indent=None if isinstance(data, list) else 1, ensure_ascii=False))
        return
    if isinstance(data, list):
        for item in data:
            print("  ".join(str(v) for v in item.values() if v is not None) if isinstance(item, dict) else item)
        return
    for key, value in data.items():
        if isinstance(value, list):
            print(f"{key} ({len(value)}):")
            for item in value:
                if isinstance(item, dict):
                    print("  " + "  ".join(f"{k}={v}" for k, v in item.items() if v not in (None, {}, [])))
                else:
                    print(f"  {item}")
        elif isinstance(value, dict):
            print(f"{key}: " + ", ".join(f"{k} {v}" for k, v in value.items()))
        else:
            print(f"{key}: {value}")


def rows(items: Iterable[sqlite3.Row]) -> list[dict[str, Any]]:
    return [dict(r) for r in items]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", type=Path, default=None)
    ap.add_argument("--json", action="store_true")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("ndjson", nargs="?", type=Path)
    for name in ("find", "skin", "plan"):
        p = sub.add_parser(name)
        p.add_argument("query", nargs="+")
        if name == "plan":
            p.add_argument("--out", type=Path, help="write the regex here for Extract.exe @file")
    a = sub.add_parser("assets")
    a.add_argument("query", nargs="+")
    a.add_argument("--kind", choices=sorted([*KINDS, "other", "unread"]))
    a.add_argument("--own", action="store_true", help="only packages under the skin folder")
    for name in ("deps", "rdeps"):
        p = sub.add_parser(name)
        p.add_argument("pkg")
        p.add_argument("--depth", type=int, default=1)
    s = sub.add_parser("search")
    s.add_argument("pattern")
    s.add_argument("--limit", type=int, default=200)
    args = ap.parse_args(argv)

    db_path = args.db or default_db()
    if args.cmd == "build":
        return build(args.ndjson or db_path.parent / "index.ndjson", db_path)
    db = Db(db_path)
    if args.cmd == "find":
        emit([dict(display=r["display"], codename=r["codename"], weapon=r["weapon"], root=r["root"])
              for r in db.find_skins(" ".join(args.query))], args.json)
    elif args.cmd == "skin":
        emit(db.skin_card(db.one_skin(" ".join(args.query))), args.json)
    elif args.cmd == "plan":
        result = db.plan(db.one_skin(" ".join(args.query)))
        if args.out:
            args.out.write_text(result["regex"], encoding="utf-8")
            result["regex"] = f"@{args.out}"
        emit(result, args.json)
    elif args.cmd == "assets":
        skin = db.one_skin(" ".join(args.query))
        found = rows(db.reach(skin["name"], args.kind))
        if args.own:
            found = [r for r in found if r["pkg"].lower().startswith(skin["root"].lower() + "/")]
        emit(found, args.json)
    elif args.cmd in ("deps", "rdeps"):
        emit(db.deps(args.pkg, args.depth, reverse=args.cmd == "rdeps"), args.json)
    elif args.cmd == "search":
        emit(rows(db.search(args.pattern, args.limit)), args.json)
    return 0


if __name__ == "__main__":
    sys.exit(main())
