"""C23 flexible-record assignments track only the fixed prefix (#4865)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_flexible_copy(world):
    directory = FIXTURES / 'flexible-copy'
    source = world.scope / 'copy.c'
    header = world.scope / 'packet.h'
    text = (directory / 'prefix.run.c').read_text()
    original = (directory / 'packet.h').read_text()
    larger = original.replace('int id;', 'long long id;')
    locked = original.replace('int id;', 'const int id;')
    marks = marker_positions(text, ('*dst = *src;', 'return 0;'), line_start=True)
    assert len(marks) == 2
    header.write_text(original)
    source.write_text(text)
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def valid(layout):
                header.write_text(layout)
                return check_valid(world, source, text, options, ('copy_packet',), marks, normalize_ir)

            before = valid(original)
            assert valid(larger)[0] != before[0], options
            header.write_text(locked)
            check_error(world, source, text, options, '*dst = *src;', '=',
                        'C structure assignment requires a modifiable destination')
            assert valid(original) == before, options
            world.same_daemon(f'C23 flexible assignment in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_flexible_copy(world)
    finally:
        world.close()
    sys.exit(bool(failures))
