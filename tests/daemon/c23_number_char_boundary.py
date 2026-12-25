"""Preserve preprocessing token boundaries around numbers and character constants (#4059)."""

import os
from pathlib import Path
import sys

from process import Env, failures


FIXTURE = (Path(__file__).resolve().parents[1] / 'own' / 'c23' / 'preprocess' /
           'phase3' / 'number-character-boundary.pp.c')
SOURCE = FIXTURE.read_text(encoding='utf-8')
FIRST_TOKEN_LINE = SOURCE.splitlines().index("P'a'") + 1


def check_rendering(world):
    source = world.scope / 'number-char.c'
    roundtrip = world.scope / 'number-char-output.c'

    def check(file, profile, language, expected, first_line=1):
        standard = 'c23' if language == 'c' else 'c++26'
        args = ['-x', language, f'-std={standard}', f'-fcompat={profile}', '-E', file.name]
        cold = world.cxx(args, world.scope, world.cold)
        resident = world.cxx(args, world.scope, world.daemon)
        assert cold == resident and cold[0] == 0 and not cold[2], (args, cold, resident)
        marker, _, body = cold[1].partition(b'\n')
        assert marker == f'# {first_line} "{file.name}"'.encode('utf-8'), (args, cold[1])
        lines = body.decode('utf-8').splitlines()
        assert lines == expected, (args, lines, expected)
        return body

    def write(file, contents):
        incoming = file.with_suffix('.incoming')
        incoming.write_bytes(contents)
        incoming.replace(file)

    def lines(number, separator):
        return [f"{number}{separator}{literal}" for literal in ("'a'", "'7'", "'_'", "'ab'")] + [
            number + r"'\n'", number + r"'\x41'", f"{number}'+'", f"{number} 'z'", f"{number} L'x'",
            f'{number}"q"', f".5{separator}'b'", "1'000",
        ]

    pid = None
    for number in ('1', '23', '1'):
        write(source, SOURCE.replace('#define P 1', f'#define P {number}').encode('utf-8'))
        for profile in ('spec', 'gcc', 'clang'):
            c = lines(number, ' ')
            rendered = check(source, profile, 'c', c, FIRST_TOKEN_LINE)
            if pid is None:
                pid = world.pid()
            check(source, profile, 'c++', lines(number, ''), FIRST_TOKEN_LINE)
            write(roundtrip, rendered)
            check(roundtrip, profile, 'c', c)
            world.same_daemon(f'C/C++ preprocessing-number boundaries in {profile}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_rendering(world)
    finally:
        world.close()
    sys.exit(bool(failures))
