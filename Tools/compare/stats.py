#!/usr/bin/env python3
# Copyright (C) 2026 jorgechavezxyz. GPL-2.0-or-later.
"""stats.py <results.txt>: a table of DaedalusX64 1.1.8 against PSP64 for the README."""
import re, sys
NAMES = {'NSME': 'Super Mario 64', 'NKTE': 'Mario Kart 64', 'NZSE': "Majora's Mask"}
runs = {}
for line in open(sys.argv[1]):
    if line.startswith('RESULT '):
        r = dict(re.findall(r'(\w+)=(\S+)', line))
        runs[r['id'], r['app']] = r

def cell(r, text):
    if r is None: return 'not run'
    return text(r) if r['status'] == 'ok' else r['status']
def full(r): return '%d%%' % round(100 * int(r['full_speed_seconds']) / max(1, int(r['seconds'])))
ROWS = (('Average speed', lambda r: r['speed'] + '%'), ('Slowest second', lambda r: r['slowest_second'] + '%'),
        ('Time at full speed', full), ('Pictures per second', lambda r: r['fps']),
        ('Broken sound', lambda r: '%.1f%%' % (100 * int(r['gaps']) / max(1, int(r['sound_blocks'])))))
print('| Game, with sound | | DaedalusX64 1.1.8 | PSP64 |\n| --- | --- | --- | --- |')
for game in dict.fromkeys(g for g, _ in runs):
    old, new = runs.get((game, 'daedalus-1.1.8')), runs.get((game, 'psp64'))
    for i, (name, text) in enumerate(ROWS):
        print('| %s | %s | %s | %s |' % (NAMES.get(game, game) if i == 0 else '', name, cell(old, text), cell(new, text)))
clocks = {r['cpu_mhz'] for r in runs.values() if 'cpu_mhz' in r}
if len(clocks) > 1: print('WARNING: different clocks:', clocks, file=sys.stderr)
