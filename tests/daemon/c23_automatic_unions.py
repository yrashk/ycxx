"""First-member initialization of C23 automatic unions and resident edits (#4884)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_unions(world):
    directory = FIXTURES / 'automatic-unions'
    source = world.scope / 'unions.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    wider = original.replace('unsigned char code', 'unsigned short code')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('.value = n + 13', '.value = n + 31')
    assert original != wider and provider != edited
    excess = (directory / 'excess.reject.c').read_text()
    incomplete = (directory / 'incomplete.reject.c').read_text()
    mismatch = (directory / 'wrong-kind.reject.c').read_text()
    functions = ('cleared', 'positional', 'designated', 'converted')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                marks = marker_positions(text, ('return inspect_',))
                assert len(marks) == len(functions), marks
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            for layout, text, changed in ((original, edited, 'designated'), (wider, provider, 'converted')):
                header.write_text(layout)
                binary, ir = valid(text)
                assert binary != before[0], (options, changed)
                for name in functions:
                    if name != changed:
                        assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            check_error(world, source, excess, options, '19, 23', '23')
            check_error(world, source, incomplete, options, 'Pending item', 'item')
            check_error(world, source, mismatch, options, 'union Ticket', 'Ticket')
            assert valid(provider) == before, options
            world.same_daemon(f'C23 automatic unions in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_unions(world)
    finally:
        world.close()
    sys.exit(bool(failures))
