"""Test reader: what the last entry of every pause screen said (S2_MENU_TRACE=1): "Co-op", "Friends", or nothing seen.

    python tools\\pausewords.py LOG ...
"""
import re
import sys

for f in sys.argv[1:]:
    ls = open(f, encoding="utf-8", errors="replace").read().splitlines()
    seen = {}
    for i, l in enumerate(ls):
        if 'widget 17 says "Quit Game"' not in l:
            continue
        m = re.search(r'widget 19 says "(.*?)"', " ".join(ls[i + 1:i + 3]))
        what = m[1] if m else "(not seen)"
        seen[what] = seen.get(what, 0) + 1
    print(f, ", ".join("%s: %d" % kv for kv in sorted(seen.items())) or "no pause screen")
    for l in ls:
        if "committed memory" in l:
            print("    " + re.sub(r"\\[\\w+\\] \\[t[0-9a-f]+\\] ", "", l)[:170])
