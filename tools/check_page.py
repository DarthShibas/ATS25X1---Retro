#!/usr/bin/env python3
"""Does the front page belong to the current version? Run it before every push: python3 tools/check_page.py
The same file is in every MIKA and KITSUNE repository; what differs is in tools/page.json:
  version    [file, pattern]: where the source says its version
  firmware   the released file, {v} stands for the version ("" if it isn't in the repository)
  changelog  the heading of a version in CHANGELOG.md
  headings   what README.md must have, in this order
  pictures   the version the pictures were taken from. Look at them, take new ones, then change it. null: none yet"""
import glob, json, os, re, sys
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
rd = lambda p: open(p, encoding="utf-8").read()
C, bad = json.load(open("tools/page.json")), []
page, log = rd("README.md"), rd("CHANGELOG.md")
m = re.search(C["version"][1], rd(C["version"][0]), re.M); V = m[1] if m else sys.exit("no version in " + C["version"][0])
title = re.search(r"^# (.*)$", page, re.M)[1]
if not re.search(rf"\bv?{re.escape(V)}\b", title): bad.append(f"the title doesn't say {V}: {title}")
heads = re.findall(r"^## (.*)$", page, re.M); at = -1
for h in C["headings"]:
    h = h.replace("{v}", V)
    if h not in heads: bad.append(f"README.md has no '## {h}'")
    elif heads.index(h) < at: bad.append(f"'## {h}' is out of order")
    else: at = heads.index(h)
for h in heads:
    if re.match(r"(New|Changes) in ", h) and V not in h: bad.append(f"'## {h}' belongs in CHANGELOG.md")
first = re.search(r"^## (.*)$", log, re.M)[1]
if first != C["changelog"].replace("{v}", V): bad.append(f"CHANGELOG.md begins with '{first}', not {V}")
if C["firmware"]:
    f = C["firmware"].replace("{v}", V)
    if not os.path.exists(f): bad.append(f + " is missing")
    for o in glob.glob(re.sub(r"\{v\}", "*", C["firmware"])):
        if o != f: bad.append(o + " is an old version")
if C["pictures"] and C["pictures"] != V: bad.append(f"the pictures are from {C['pictures']}, not {V}")
for l in re.findall(r"\]\(([^)#\s]+)[^)]*\)", page) + re.findall(r'src="([^"]+)"', page):
    if "://" not in l and not os.path.exists(l): bad.append("missing: " + l)
print("\n".join("BAD  " + b for b in bad) or f"ok   the front page belongs to {V}"); sys.exit(bool(bad))
