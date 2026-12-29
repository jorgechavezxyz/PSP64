#!/usr/bin/env python3
# Copyright (C) 2026 jorgechavezxyz. GPL-2.0-or-later.
"""prx.py <EBOOT.PBP> <program.prx>: takes the program out of a PSP application, byte for byte."""
import struct, sys
data = open(sys.argv[1], 'rb').read()
assert data[:4] == b'\0PBP', 'not a PBP file'
offsets = struct.unpack('<8I', data[8:40])
program = data[offsets[6]:offsets[7]]
assert program[:4] == b'\x7fELF', 'the program is encrypted'
open(sys.argv[2], 'wb').write(program)
