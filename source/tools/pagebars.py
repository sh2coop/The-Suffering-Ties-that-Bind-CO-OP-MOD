#!/usr/bin/env python3
"""What is beside a whole-screen menu page in the pictures of a run (tools/pagebars.sh).

For each mark picture of the run that shows the page (its sides are black): the columns and rows of the picture
that are neither black nor part of the page, which is what the level's work picture looks like when the black
beside the page does not reach the page (xdk/d3d8.cpp PageBars): a flat grey line along an edge.

    python tools/pagebars.py runs/<name>
"""
import glob
import sys

import numpy as np
from PIL import Image


def lines(mean, spread, lo, hi):
    """runs of columns (or rows) that are flat and lit over their whole length, with black on one side at least"""
    out = []
    i = lo
    while i < hi:
        if mean[i] > 60 and spread[i] < 12:
            j = i
            while j + 1 < hi and mean[j + 1] > 60 and spread[j + 1] < 12:
                j += 1
            if j - i < 12 and (mean[max(i - 2, 0)] < 12 or mean[min(j + 2, len(mean) - 1)] < 12):
                out.append((i, j, int(round(float(mean[i:j + 1].mean()) / 3))))
            i = j + 1
        else:
            i += 1
    return out


def main():
    run = sys.argv[1]
    files = sorted(glob.glob(run + '/mark_*.jpg'))
    if not files:
        print('no mark pictures in', run)
        return 1
    found = 0
    for f in files:
        a = np.asarray(Image.open(f).convert('RGB')).astype(int).sum(axis=2)
        h, w = a.shape
        col_mean, col_spread = a.mean(axis=0), a.std(axis=0)
        row_mean, row_spread = a.mean(axis=1), a.std(axis=1)
        # a picture of the page: black at both sides (a wide picture) or at top and bottom (a narrow one)
        side = col_mean[:max(w // 40, 4)].mean() < 6 and col_mean[-max(w // 40, 4):].mean() < 6
        ends = row_mean[:max(h // 40, 4)].mean() < 6 and row_mean[-max(h // 40, 4):].mean() < 6
        name = f.replace('\\', '/').split('/')[-1]
        if not side and not ends:
            print('%s  %d x %d  not a page with black beside it' % (name, w, h))
            continue
        c = lines(col_mean, col_spread, 0, w)
        r = lines(row_mean, row_spread, 0, h) if ends else []
        found += len(c) + len(r)
        lit = np.where(a.max(axis=0) > 40)[0]
        what = ', '.join(['columns %d to %d (grey %d)' % x for x in c] + ['rows %d to %d (grey %d)' % x for x in r]) or 'no line'
        print('%s  %d x %d  the page is lit from column %d to %d: %s' % (name, w, h, lit[0] if len(lit) else -1, lit[-1] if len(lit) else -1, what))
    print('%d line(s) in %d picture(s)' % (found, len(files)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
