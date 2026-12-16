#!/usr/bin/env python3
"""Second pass: switches and comparisons on item-like expressions holding a candidate id.

Usage: python3 -I scan_switch.py <rac2-decomp dir> <out.txt>
"""
import os, re, sys

ROOT, OUT = sys.argv[1], sys.argv[2]
CANDS = {1, 6, 11, 15, 33, 34, 35, 40, 47, 48, 52}
ITEMISH = re.compile(r"item|weapon|gadget|equip|held|slot|record|0x1248|ammo|owned|choice|inventory|request|action|vendor|seller|grant|pickup|give|\bid\b|_id\b|Id\b", re.I)
NOT_ITEMISH = re.compile(r"state|mode|map_index|level|frame|anim|sound|voice|button|pad|timer|camera|count", re.I)

def num(s):
    try: return int(s.rstrip("uUlL"), 0)
    except ValueError: return None

def find_switches(text):
    for m in re.finditer(r"\bswitch\s*\(", text):
        # expression
        i = m.end(); depth = 1
        while depth and i < len(text):
            if text[i] == "(": depth += 1
            elif text[i] == ")": depth -= 1
            i += 1
        expr = text[m.end():i - 1]
        j = text.find("{", i)
        if j < 0: continue
        depth = 0; k = j
        while k < len(text):
            if text[k] == "{": depth += 1
            elif text[k] == "}":
                depth -= 1
                if depth == 0: break
            k += 1
        body = text[j:k]
        # only top-level case labels of this switch (ignore nested switches roughly)
        labels = [num(x) for x in re.findall(r"\bcase\s+(0x[0-9A-Fa-f]+|\d+)\s*:", body)]
        yield m.start(), expr.strip(), [l for l in labels if l is not None]

lines_out = []
for dp, _, fns in os.walk(os.path.join(ROOT, "src")):
    for fn in fns:
        if not fn.endswith(".c"): continue
        path = os.path.join(dp, fn); rel = os.path.relpath(path, ROOT)
        text = open(path, errors="replace").read()
        for pos, expr, labels in find_switches(text):
            hit = CANDS & set(labels)
            if not hit: continue
            if not ITEMISH.search(expr) or NOT_ITEMISH.search(expr): continue
            ln = text.count("\n", 0, pos) + 1
            lines_out.append("SW\t%s\t%s:%d\tswitch(%s)\tlabels=%s" % (sorted(hit), rel, ln, expr[:80], sorted(set(labels))[:40]))
        for m in re.finditer(r"([\w\.\->\[\]\(\)\* ]{1,80}?)\s*([!=]=|(?<![=!<>+\-*/&|^])=(?!=))\s*(0x[0-9A-Fa-f]+|\d+)\s*[;)&|]", text):
            v = num(m.group(3))
            if v not in CANDS: continue
            lhs = m.group(1)
            if not ITEMISH.search(lhs) or NOT_ITEMISH.search(lhs): continue
            ln = text.count("\n", 0, m.start()) + 1
            line = text.splitlines()[ln - 1].strip()
            lines_out.append("CMP\t[%d]\t%s:%d\t%s" % (v, rel, ln, line[:160]))
open(OUT, "w").write("\n".join(sorted(set(lines_out))) + "\n")
print(len(lines_out))
