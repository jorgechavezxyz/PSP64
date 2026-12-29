#!/usr/bin/env python3
# compare.py <old results.txt> <new results.txt> [...]: speed per game, first file = 100%.
import re, sys
def load(p):
    r = {}
    for l in open(p, errors='replace'):
        if l.startswith('RESULT '):
            d = dict(x.split('=', 1) for x in l.split()[1:] if '=' in x); r.setdefault(d['id'], []).append(d)
    return r
files = sys.argv[1:]
if len(files) < 1: sys.exit('usage: compare.py <results.txt> [more results.txt]')
runs = [load(f) for f in files]; notes = []
def key(l): return re.sub(r'\W', '', l)
print(f'{"game":6}{"build":16}{"status":10}{"speed %":>9}{"us per VI":>11}{"time vs first":>15}')
for id in dict.fromkeys(i for r in runs for i in r):
    base = None
    for f, r in zip(files, runs):
        for d in r.get(id, [{'status': 'missing', 'build': '-'}]):
            if d['status'] != 'ok': print(f'{id:6}{d["build"]:16}{d["status"]:10}'); continue
            us = float(d['us_per_vi']); change = ''
            if base is None: base = d
            else:
                why = [k for k in ('crc', 'audio', 'from', 'to') if d[k] != base[k]]
                a, b = int(base['flips']), int(d['flips'])
                if why: change = 'not comparable'; notes.append(f'{id}: {f} differs from the first in {", ".join(why)}')
                else:
                    change = f'{100 * (us / float(base["us_per_vi"]) - 1):+.1f}%'
                    if abs(a - b) > 0.02 * a: notes.append(f'{id}: {b} frames in {f}, {a} in the first: the game did not play out the same way, so treat the change with care')
                    elif d['ram'] != base['ram']: notes.append(f'{id}: small differences in the game state in {f} (frame counts match)')
            print(f'{id:6}{d["build"]:16}{"ok":10}{float(d["speed"]):9.1f}{us:11.1f}{change:>15}')
print('\n'.join(notes))
