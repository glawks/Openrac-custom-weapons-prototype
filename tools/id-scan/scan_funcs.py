#!/usr/bin/env python3
"""Third pass: every use of a candidate constant inside an item-related function.

A function is item-related when its body names an item array (any alias), an item function,
the record table, the hand (hero +0x1248, hero_slot_item_id), the equipment or quick select
tables, or the weapons list. Within those, every candidate literal used in ==, !=, case,
assignment or as a call argument is listed, for manual review.

Usage: python3 -I scan_funcs.py <rac2-decomp> <out.tsv> [ids...]
"""
import os, re, sys

ROOT, OUT = sys.argv[1], sys.argv[2]
IDS = [int(x) for x in sys.argv[3:]] or [1, 11, 33, 35, 40]

names = {}
for fn in os.listdir(os.path.join(ROOT, "include/names")):
    for line in open(os.path.join(ROOT, "include/names", fn), errors="replace"):
        p = line.split()
        if len(p) >= 3 and p[0] == "#define":
            names[p[1]] = p[2]

ARRAY_RANGES = [  # v1.01 resident per-item arrays (start, end)
    (0x139568, 0x139568 + 80), (0x139688, 0x139688 + 224), (0x139868, 0x139868 + 224),
    (0x1A7A80, 0x1A7A80 + 56), (0x1A7AB8, 0x1A7AB8 + 56), (0x1A7AF8, 0x1A7AF8 + 56),
    (0x1A7B30, 0x1A7B30 + 56), (0x1A7B68, 0x1A7B68 + 32), (0x1A73B8, 0x1A73B8 + 32),
    (0x1A7398, 0x1A7398 + 28),
]
PAL_RANGES = [(0x1395E8, 0x1395E8 + 80), (0x139708, 0x139708 + 224), (0x1398E8, 0x1398E8 + 224),
              (0x1A7B08, 0x1A7B08 + 56 * 3 + 32 + 56), (0x1A7418, 0x1A7438 + 32)]
US2_RANGES = [(0x1A7A88, 0x1A7A88 + 56 * 3 + 32 + 56)]
SYM = re.compile(r"D_(?:(PAL|US2)_)?(?:L\d\d_)?([0-9A-F]{8})")

def item_symbol(tok):
    t = names.get(tok, tok)
    m = SYM.fullmatch(t)
    if not m: return False
    a = int(m.group(2), 16)
    rng = PAL_RANGES if m.group(1) == "PAL" else US2_RANGES if m.group(1) == "US2" else ARRAY_RANGES
    return any(s <= a < e for s, e in rng)

ITEM_FUNCS = {"func_00288308", "func_002AD860", "func_L00_002D3F30", "func_00287EB0", "func_002887B0",
              "func_00336F20", "func_002883E8", "func_002886C8", "func_002908D0"}
for n, t in list(names.items()):
    if t in ITEM_FUNCS: ITEM_FUNCS.add(n)
EXTRA = re.compile(r"hero_slot_item_id|0x1248\b|g_weapon_table|g_weapon_l\d\d_table|record_table|"
                   r"g_menu_choice_table|weapon_spend_ammo|get_ammo\(|ITEM_ENTRY|ITEM_DEF|MENU_ITEMS")

def functions(text):
    out = []; depth = 0; start = None; hdr_start = 0; name = "?"
    for i, ch in enumerate(text):
        if ch == "{":
            if depth == 0:
                start = i
                m = re.findall(r"(\w+)\s*\(", text[hdr_start:i]); name = m[-1] if m else "?"
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0 and start is not None:
                out.append((name, start, text[start:i + 1])); hdr_start = i + 1; start = None
        elif ch == ";" and depth == 0:
            hdr_start = i + 1
    return out

rows = []
pat = {v: re.compile(r"(==|!=|\bcase|[^=!<>]=|[(,])\s*(?:\(\w+\)\s*)?(%d|0x0*%X)\b(?!\s*[\.\[])" % (v, v)) for v in IDS}
for dp, _, fns in os.walk(os.path.join(ROOT, "src")):
    for fn in fns:
        if not fn.endswith(".c"): continue
        path = os.path.join(dp, fn); rel = os.path.relpath(path, ROOT)
        text = open(path, errors="replace").read()
        for fname, start, body in functions(text):
            toks = set(re.findall(r"\b[A-Za-z_]\w*\b", body))
            related = EXTRA.search(body) or any(t in ITEM_FUNCS for t in toks) or any(item_symbol(t) for t in toks)
            if not related: continue
            line0 = text.count("\n", 0, start) + 1
            lines = body.splitlines()
            for v, p in pat.items():
                for m in p.finditer(body):
                    ln = body.count("\n", 0, m.start())
                    rows.append("%d\t%s:%d\t%s\t%s" % (v, rel, line0 + ln, fname, lines[ln].strip()[:170]))
open(OUT, "w").write("\n".join(sorted(set(rows))) + "\n")
print(len(set(rows)))
