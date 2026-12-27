#!/usr/bin/env python3
"""Finds compiled shaders that would hang the Switch's graphics chip.

    SHADERS=<folder> python3 emulate.py build/NAME.elf romfs 3        writes every shader as the console's own driver compiles it
    python3 check-shaders.py <folder>

Mesa's nouveau driver ends a shader with RET instead of EXIT when main() has an early `return`. The chip then waits forever: a black screen from the
album, "the software was closed" with full memory, and no crash report. Emulators and PCs draw such a shader without complaint."""
import glob, os, struct, sys
OPS = [(0xe240, "BRA"), (0xe290, "SSY"), (0xf0f8, "SYNC"), (0xe300, "EXIT"), (0xe2a0, "PBK"), (0xe340, "BRK"), (0xe2b0, "PCNT"), (0xe350, "CONT"), (0xe320, "RET"), (0xe330, "KIL"), (0xe260, "CAL"), (0xe220, "JCAL"), (0xe2c0, "PRET"), (0xe230, "PEXIT")]
if len(sys.argv) != 2: sys.exit(__doc__)
files = sorted(glob.glob(os.path.join(sys.argv[1], "*.bin"))); bad = 0
for f in files:
    code = open(f, "rb").read(); n = {}
    for i in range(0, len(code) - 7, 8):
        if i % 32 == 0: continue # every fourth word only holds timing
        top = struct.unpack_from("<Q", code, i)[0] >> 48
        for op, name in OPS:
            if top & 0xfff0 == op: n[name] = n.get(name, 0) + 1
    wrong = "EXIT" not in n or "RET" in n and "PRET" not in n and "CAL" not in n; bad += wrong
    print(f"{os.path.basename(f):28} {len(code):6} bytes  {' '.join(f'{k}:{v}' for k, v in sorted(n.items()))}{'   <-- WOULD HANG: remove the early return from its main()' if wrong else ''}")
if not files: sys.exit("No shaders in this folder. The emulator run did not get as far as compiling them.")
print(f"{len(files)} shaders, {bad} bad"); sys.exit(bool(bad))
