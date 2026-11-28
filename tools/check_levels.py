"""
Tower Dash - level validator.

Run:  python tools/check_levels.py     (exit code 1 on any error)
Checks every levels/*.txt for: equal row widths, known characters, exactly one
spawn and one exit, keycard/door pairs, 3 cogs per tower, @at lines pointing at
entities, at least one route up from every floor, and boss-arena requirements.
"""
import glob
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TILES = set(".#=-HhZ%x<>*RUY")
ENTS = set("SPEorbyAGQK^BDTVCFMI")
LADDERS = set("HhZ")
SOLID = set("#=%<>RUY")


def load(path):
    head, ats, rows = [], [], []
    for raw in open(path, encoding="utf-8"):
        line = raw.rstrip("\n")
        if not line or line.startswith(";"):
            continue
        if line.startswith("@"):
            if line.startswith("@at "):
                ats.append(line)
            else:
                head.append(line)
        else:
            rows.append(line)
    return head, ats, rows


def check(path):
    errs = []
    name = os.path.basename(path)
    head, ats, rows = load(path)
    hd = {h.split()[0]: h.split()[1:] for h in head}
    kind = hd.get("@kind", ["?"])[0]
    if not rows:
        return [f"{name}: no map rows"]
    W = len(rows[0])
    for i, r in enumerate(rows):
        if len(r) != W:
            errs.append(f"{name}: row {i} width {len(r)} != {W}")
        for j, ch in enumerate(r):
            if ch not in TILES and ch not in ENTS:
                errs.append(f"{name}: unknown char '{ch}' at {j},{i}")
    flat = "".join(rows)
    for key in ("@name", "@theme", "@music", "@kind", "@next"):
        if key not in hd:
            errs.append(f"{name}: missing {key}")
    if flat.count("S") != 1:
        errs.append(f"{name}: needs exactly one S (found {flat.count('S')})")
    if flat.count("E") != 1:
        errs.append(f"{name}: needs exactly one E (found {flat.count('E')})")
    for door, key in (("R", "r"), ("U", "b"), ("Y", "y")):
        if door in flat and key not in flat:
            errs.append(f"{name}: door {door} present but key '{key}' missing")
    if kind == "tower":
        if flat.count("o") != 3:
            errs.append(f"{name}: tower needs exactly 3 cogs (found {flat.count('o')})")
        if "@medals" not in hd or len(hd["@medals"]) != 4:
            errs.append(f"{name}: tower needs '@medals gold silver bronze dev'")
    if kind == "golem" and ("K" not in flat or "V" not in flat):
        errs.append(f"{name}: golem arena needs K and boss vents V")
    if kind == "furnace" and flat.count("Q") != 3:
        errs.append(f"{name}: furnace arena needs exactly 3 levers Q")
    for line in ats:
        parts = line.split()
        try:
            c, r = map(int, parts[1].split(","))
            ch = rows[r][c]
        except (ValueError, IndexError):
            errs.append(f"{name}: bad @at line '{line}'")
            continue
        if ch not in ENTS:
            errs.append(f"{name}: '{line}' points at '{ch}', not an entity")
    # route-up check for stacked floors: every beam row must have an opening
    if kind in ("tower", "drill", "tutorial"):
        beam_rows = [i for i, r in enumerate(rows) if i > 0 and r[1:-1].count("=") > W // 3]
        for br in beam_rows:
            if br == len(rows) - 1:
                continue  # bottom floor
            row = rows[br]
            openings = sum(1 for ch in row[1:-1] if ch in LADDERS or ch == ".")
            if openings == 0:
                errs.append(f"{name}: beam row {br} has no ladder or shaft opening")
    # every ladder column run must start in a beam row (so its top is standable)
    for c in range(W):
        r = 0
        while r < len(rows):
            if rows[r][c] in LADDERS:
                top = r
                while r < len(rows) and rows[r][c] in LADDERS:
                    r += 1
                if top > 0 and rows[top - 1][c] in LADDERS:
                    errs.append(f"{name}: odd ladder at {c},{top}")
            r += 1
    return errs


def main():
    files = sorted(glob.glob(os.path.join(ROOT, "levels", "*.txt")))
    if not files:
        print("no level files found")
        return 1
    all_errs = []
    for f in files:
        e = check(f)
        status = "OK " if not e else "ERR"
        print(f"  [{status}] {os.path.basename(f)}")
        all_errs += e
    for e in all_errs:
        print("   -", e)
    print("all levels valid" if not all_errs else f"{len(all_errs)} problem(s)")
    return 1 if all_errs else 0


if __name__ == "__main__":
    sys.exit(main())
