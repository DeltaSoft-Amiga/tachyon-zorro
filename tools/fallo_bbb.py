#!/usr/bin/env python3
"""tools/fallo_bbb.py FILE.s... - looks in gcc's assembly for the fault of -fbbb=p (bebbo's gcc 6.5.0b, 2026-12-16).

The pass moves "move.l aN,dM" out of a loop that ends in the middle: the copy after the unconditional jump is dead, and
the one at the exit label is taken after the last (aN)+, one too far. Prints each place and the count of each file."""
import re
import sys

total = 0
for name in sys.argv[1:]:
    lines = [l.strip() for l in open(name, encoding="latin-1") if l.strip()]
    n, function = 0, ""
    for i, l in enumerate(lines[:-2]):
        if re.match(r"_\w+.*:$", l):
            function = l
        if (re.match(r"move\.l a\d,d\d$", l) and i and re.match(r"(jra|bra)", lines[i - 1])
                and lines[i + 1].endswith(":") and lines[i + 2] == l):
            n += 1
            print("  %s %s %s | %s" % (name, function, l, lines[i + 1]))
    print(name, n)
    total += n
sys.exit(1 if total else 0)
