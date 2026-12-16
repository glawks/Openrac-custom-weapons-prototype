#!/usr/bin/env python3
"""Scan rac2-decomp C (all releases) for constant references to candidate item ids.

Usage: python3 -I scan_ids.py <rac2-decomp dir> <out.json>

Finds, per candidate id:
  A. a symbol (D_..., or a readable name) whose address is an element of a per-item array
  B. an item-array base indexed by a constant: base[N], base + N, *(base + N)
  C. a raw numeric address inside an item array
  D. a call to a known item-taking function with the id as its first argument
  E. a `case N:` or `== N` / `!= N` inside a function that touches an item array or item function
"""
import json, os, re, sys

ROOT = sys.argv[1]
OUT = sys.argv[2]
CANDIDATES = [0, 1, 6, 11, 15, 33, 34, 35, 40, 47, 48, 52]

# Per-item arrays: name -> (elem size, count, {release: base})
ARRAYS = {
    "record_row(u8)":  (1, 56, {"us": 0x139568, "pal": 0x1395E8, "us2": 0x139568}),
    "ammo(s32)":       (4, 56, {"us": 0x139688, "pal": 0x139708, "us2": 0x139688}),
    "xp(s32)":         (4, 56, {"us": 0x139868, "pal": 0x1398E8, "us2": 0x139868}),
    "owned(u8)":       (1, 56, {"us": 0x1A7AF8, "pal": 0x1A7B80, "us2": 0x1A7B00}),
    "new(u8)":         (1, 56, {"us": 0x1A7B30, "pal": 0x1A7BB8, "us2": 0x1A7B38}),
    "mods(u8,chunk42)": (1, 56, {"us": 0x1A7A80, "pal": 0x1A7B08, "us2": 0x1A7A88}),
    "chunk45(u8)":     (1, 56, {"us": 0x1A7AB8, "pal": 0x1A7B40, "us2": 0x1A7AC0}),
}

# Item-taking functions (v1.01 names), first argument = item id. Verified by reading each body.
ITEM_FUNCS = {
    "func_00288308": "GiveInventoryItem (Item_Give)",
    "func_002AD860": "Item_Equip",
    "func_L00_002D3F30": "Weapon_TakeAmmo",
    "func_00287EB0": "Weapon_LevelUp",
    "func_002887B0": "Item_Upgrade",
    "func_00336F20": "Item_Colors",
}

def load_names():
    m = {}
    for d in ("include/names",):
        for fn in os.listdir(os.path.join(ROOT, d)):
            if not fn.endswith(".h"):
                continue
            for line in open(os.path.join(ROOT, d, fn), errors="replace"):
                p = line.split()
                if len(p) >= 3 and p[0] == "#define":
                    m[p[1]] = p[2]
    return m

SYM = re.compile(r"\bD_(?:(PAL|US2)_)?(?:L(\d\d)_)?([0-9A-Fa-f]{8})\b")

def release_of(path):
    rel = os.path.relpath(path, os.path.join(ROOT, "src"))
    if rel.startswith("pal/"): return "pal"
    if rel.startswith("us2/"): return "us2"
    return "us"  # shared C: v1.01 addresses, identical code in every release

def element(addr, release, tagged):
    """Which array element a resident address is. Untagged D_ symbols are v1.01 addresses
    in every release; D_PAL_/D_US2_ are the release's own."""
    rel = release if tagged else "us"
    for name, (size, count, bases) in ARRAYS.items():
        b = bases[rel]
        if b <= addr < b + size * count:
            off = addr - b
            return name, off // size, off % size
    return None

def parse_int(s):
    s = s.strip().rstrip("uUlL")
    try:
        return int(s, 0)
    except ValueError:
        return None

def functions(text):
    """Split C text into (name, body) by top-level braces."""
    out = []
    depth = 0; start = None; header_start = 0
    for i, ch in enumerate(text):
        if ch == "{":
            if depth == 0:
                start = i
                hdr = text[header_start:i]
                m = re.findall(r"(\w+)\s*\(", hdr)
                name = m[-1] if m else "?"
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0 and start is not None:
                out.append((name, start, text[start:i + 1]))
                header_start = i + 1
                start = None
        elif ch == ";" and depth == 0:
            header_start = i + 1
    return out

def main():
    names = load_names()
    # readable names of item arrays and item functions
    rev = {}
    for n, target in names.items():
        rev.setdefault(target, []).append(n)
    item_func_names = dict(ITEM_FUNCS)
    for f, desc in ITEM_FUNCS.items():
        for n in rev.get(f, []):
            item_func_names[n] = desc
    base_names = {}
    for n, target in list(names.items()) + [(k, k) for k in set(names.values())]:
        m = SYM.fullmatch(target)
        if not m: continue
        addr = int(m.group(3), 16)
        tagged = m.group(1) is not None
        for rel_name in (["pal"] if m.group(1) == "PAL" else ["us2"] if m.group(1) == "US2" else ["us"]):
            e = element(addr, rel_name, tagged)
            if e and e[1] == 0 and e[2] == 0:
                base_names[n] = (e[0], m.group(1))

    hits = {c: [] for c in CANDIDATES}
    srcroot = os.path.join(ROOT, "src")
    nfiles = 0
    for dp, _, fns in os.walk(srcroot):
        for fn in fns:
            if not fn.endswith((".c", ".h", ".inc")): continue
            path = os.path.join(dp, fn)
            relp = os.path.relpath(path, ROOT)
            release = release_of(path)
            text = open(path, errors="replace").read()
            nfiles += 1
            # expand readable names to their D_ symbol for kinds A and C
            for fname, fstart, body in functions(text):
                line0 = text.count("\n", 0, fstart) + 1
                touches = False
                # A: symbols that are array elements
                for tok in set(re.findall(r"\b[A-Za-z_]\w*\b", body)):
                    target = names.get(tok, tok)
                    m = SYM.fullmatch(target)
                    if not m: continue
                    tagged = m.group(1) is not None
                    rel_name = {"PAL": "pal", "US2": "us2"}.get(m.group(1), "us")
                    e = element(int(m.group(3), 16), rel_name, tagged)
                    if not e: continue
                    touches = True
                    arr, idx, sub = e
                    if idx in hits and not (idx == 0 and sub == 0):
                        for ln, line in enumerate(body.splitlines()):
                            if re.search(r"\b%s\b" % re.escape(tok), line):
                                hits[idx].append(dict(kind="A element symbol", file=relp, func=fname,
                                    line=line0 + ln, release=release, array=arr, sub=sub, sym=tok, text=line.strip()))
                # B: base[N] / base + N
                for bn, (arr, tag) in base_names.items():
                    if not re.search(r"\b%s\b" % re.escape(bn), body): continue
                    touches = True
                    for mm in re.finditer(r"\b%s\b\s*(?:\[\s*(0x[0-9A-Fa-f]+|\d+)\s*\]|\+\s*(0x[0-9A-Fa-f]+|\d+)\b)" % re.escape(bn), body):
                        v = parse_int(mm.group(1) or mm.group(2))
                        size = ARRAYS[arr][0]
                        idx = v if mm.group(1) else v // size if size > 1 else v
                        if idx in hits:
                            ln = body.count("\n", 0, mm.start())
                            hits[idx].append(dict(kind="B constant index", file=relp, func=fname, line=line0 + ln,
                                release=release, array=arr, sym=bn, text=body.splitlines()[ln].strip()))
                # C: raw addresses
                for mm in re.finditer(r"0x00?([12][0-9A-Fa-f]{5})\b", body):
                    addr = int(mm.group(1), 16)
                    for rel_name in ({"us"} | {release}):
                        e = element(addr, rel_name, True)
                        if e and e[1] in hits and not (e[1] == 0 and e[2] == 0):
                            ln = body.count("\n", 0, mm.start())
                            hits[e[1]].append(dict(kind="C raw address", file=relp, func=fname, line=line0 + ln,
                                release=release, array=e[0], text=body.splitlines()[ln].strip()))
                # D: item function calls with a constant first argument
                for fnm, desc in item_func_names.items():
                    for mm in re.finditer(r"\b%s\s*\(\s*(0x[0-9A-Fa-f]+|\d+)\s*[,)]" % re.escape(fnm), body):
                        touches = True
                        v = parse_int(mm.group(1))
                        if v in hits:
                            ln = body.count("\n", 0, mm.start())
                            hits[v].append(dict(kind="D item call", file=relp, func=fname, line=line0 + ln,
                                release=release, callee=desc, text=body.splitlines()[ln].strip()))
                    if re.search(r"\b%s\b" % re.escape(fnm), body):
                        touches = True
                # E: case labels / comparisons in item-touching functions
                if touches:
                    for mm in re.finditer(r"\bcase\s+(0x[0-9A-Fa-f]+|\d+)\s*:|[!=]=\s*(0x[0-9A-Fa-f]+|\d+)\b", body):
                        v = parse_int(mm.group(1) or mm.group(2))
                        if v in hits and v not in (0, 1):
                            ln = body.count("\n", 0, mm.start())
                            hits[v].append(dict(kind="E case/compare in item code", file=relp, func=fname,
                                line=line0 + ln, release=release, text=body.splitlines()[ln].strip()))
    json.dump(dict(files=nfiles, hits={str(k): v for k, v in hits.items()}), open(OUT, "w"), indent=1)
    for c in CANDIDATES:
        kinds = {}
        for h in hits[c]:
            kinds[h["kind"]] = kinds.get(h["kind"], 0) + 1
        print(c, kinds)
    print("files scanned:", nfiles)

if __name__ == "__main__":
    main()
