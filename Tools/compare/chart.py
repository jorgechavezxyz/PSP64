#!/usr/bin/env python3
# Copyright (C) 2026 jorgechavezxyz. GPL-2.0-or-later.
"""chart.py <results.txt> <folder>: the README's charts (speed and sound, light and dark) from a comparison run."""
import re, sys
GAMES = (('NSME', 'Super Mario 64'), ('NKTE', 'Mario Kart 64'), ('NZSE', "Majora's Mask"))
MODES = {'light': dict(bg='#ffffff', ink='#191919', dim='#666666', grid='#e6e6e6', a='#257de0', b='#f47230'),
         'dark': dict(bg='#191919', ink='#efefef', dim='#9c9c9c', grid='#333333', a='#338ced', b='#e76624')}
runs = {}
for line in open(sys.argv[1]):
    if line.startswith('RESULT status=ok'):
        r = dict(re.findall(r'(\w+)=(\S+)', line)); runs[r['id'], r['app']] = r

def chart(name, title, note, value, top, ticks):
    for mode, c in MODES.items():
        x0, x1, y = 170, 700, 96
        px = lambda v: x0 + (x1 - x0) * v / top
        o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 800 340" width="800" height="340" role="img" aria-label="{title}" '
             'font-family="-apple-system,BlinkMacSystemFont,Segoe UI,Helvetica,Arial,sans-serif">',
             f'<rect width="800" height="340" rx="8" fill="{c["bg"]}"/>',
             f'<text x="24" y="34" font-size="18" font-weight="600" fill="{c["ink"]}">{title}</text>',
             f'<text x="24" y="56" font-size="13" fill="{c["dim"]}">{note}</text>',
             f'<rect x="560" y="22" width="12" height="12" rx="2" fill="{c["a"]}"/><text x="578" y="33" font-size="13" fill="{c["ink"]}">PSP64</text>',
             f'<rect x="636" y="22" width="12" height="12" rx="2" fill="{c["b"]}"/><text x="654" y="33" font-size="13" fill="{c["ink"]}">DaedalusX64 1.1.8</text>']
        for t in ticks:
            o.append(f'<line x1="{px(t):.1f}" x2="{px(t):.1f}" y1="78" y2="304" stroke="{c["grid"]}"/>'
                     f'<text x="{px(t):.1f}" y="322" font-size="12" text-anchor="middle" fill="{c["dim"]}">{t}%</text>')
        for gid, game in GAMES:
            o.append(f'<text x="{x0 - 14}" y="{y + 26}" font-size="14" text-anchor="end" fill="{c["ink"]}">{game}</text>')
            for app, col in (('psp64', c['a']), ('daedalus-1.1.8', c['b'])):
                v = value(runs[gid, app]); w = px(v) - x0; r = min(4, w)
                if w > 0:
                    o.append(f'<path d="M{x0} {y}h{w - r:.1f}a{r:.1f} {r:.1f} 0 0 1 {r:.1f} {r:.1f}v{20 - 2 * r:.1f}a{r:.1f} {r:.1f} 0 0 1 -{r:.1f} {r:.1f}h-{w - r:.1f}z" fill="{col}"/>')
                o.append(f'<text x="{x0 + w + 8:.1f}" y="{y + 15}" font-size="13" font-weight="600" fill="{c["ink"]}">{v:.1f}%</text>')
                y += 22
            y += 28
        open(f'{sys.argv[2]}/{name}-{mode}.svg', 'w').write('\n'.join(o) + '\n</svg>\n')

chart('speed', 'Average speed with sound', '100% = a real N64. Longer is better.', lambda r: float(r['speed']), 100, (0, 25, 50, 75, 100))
chart('sound', 'Broken sound', 'Blocks of sound that break off into silence. Shorter is better.',
      lambda r: 100 * int(r['gaps']) / int(r['sound_blocks']), 50, (0, 10, 20, 30, 40, 50))
