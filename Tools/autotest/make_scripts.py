#!/usr/bin/env python3
# Writes scripts/*.txt. Line format: <from_vi> <to_vi> [A B Z START UP DOWN LEFT RIGHT L R CU CD CL CR] [X=n Y=n] [SHOT]
# VIs count from power-on (60 per second). Changing a script or autotest.txt breaks comparison with older results.
import os
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'scripts'); os.makedirs(D, exist_ok=True)
taps = lambda b, a, z, s: [f'{v} {v+5} {b}' for v in range(a, z, s)]
def write(name, about, lines): open(f'{D}/{name}.txt', 'w').write(f'# {about}\n' + '\n'.join(lines) + '\n')

write('majora', "New file, intro cutscene, then Link in the Lost Woods from about VI 14600",
  taps('START', 1000, 1200, 120) + taps('A', 1300, 1560, 120) + ['1700 1705 START'] + taps('A', 1800, 14500, 90) + [
  '14650 15250 Y=80', '14900 14905 A', '15050 15055 A', '15300 15305 B', '15330 15335 B', '15360 15365 B', '15450 15900 X=70 Y=30',
  '15600 15605 A', '15950 15955 B', '16000 16500 X=-70 Y=40', '16200 16205 A', '16550 16700 B', '16750 17300 Y=-80', '17000 17005 A',
  '17350 17900 X=50 Y=60', '17600 17605 A', '17950 17955 B'])
write('mariokart', "Mario GP 50cc, Mario, Mushroom Cup: most of a lap of Luigi Raceway, green light at VI 2560",
  taps('START', 500, 700, 90) + taps('A', 800, 2000, 90) + ['2560 9000 A', '3150 4100 X=-30', '4110 4400 X=30', '4600 4900 X=35', '4960 9000 X=20'])
C = [(80, 0), (57, 57), (0, 80), (-57, 57), (-80, 0), (-57, -57), (0, -80), (57, -57)]
write('mario64', "New file, intro, then Mario runs circles, jumps and punches outside the castle from VI 4200",
  taps('START', 400, 800, 90) + taps('A', 900, 4100, 60) + ['4200 4380 Y=80'] +
  [f'{4400+i*60} {4459+i*60} X={C[(i+2)%8][0]} Y={C[(i+2)%8][1]}' for i in range(52)] +
  [f'{v} {v+5} {b}' for v, b in zip(range(4430, 7500, 110), ['A', 'B', 'A', 'A'] * 9)])
