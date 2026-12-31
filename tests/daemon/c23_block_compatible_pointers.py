"""Compatible shadowed C23 record referents and qualification edits (#4898)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_pointers(world):
    directory = FIXTURES / 'block-compatible-pointers'
    source = world.scope / 'pointers.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    provider = (directory / 'provider.h').read_text()
    swapped = original.replace('int x; int y;', 'int y; int x;')
    matching = provider.replace('int x; int y;', 'int y; int x;')
    assert swapped != original and matching != provider
    functions = ('initialize', 'assign', 'read_only')
    order = (directory / 'order.reject.c').read_text()
    drop = (directory / 'drop.reject.c').read_text()
    incomplete = (directory / 'incomplete.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=functions):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # Only the header changes between a valid assignment and a mismatched one.
            header.write_text(swapped)
            assert valid(matching)[0] != before[0], options
            valid(order, ('order',))
            header.write_text(original)
            check_error(world, source, order, options, 'local = source;', 'source', syntax_only=True)
            check_error(world, source, drop, options, '*local = source;', 'source', syntax_only=True)
            valid(drop.replace('struct Pair *local', 'const struct Pair *local'), ('drop',))
            check_error(world, source, incomplete, options, '*local = source;', 'source', syntax_only=True)
            valid(incomplete.replace('struct Pair;', 'struct Pair { int x; int y; };'), ('incomplete',))
            assert valid(provider) == before, options
            world.same_daemon(f'C23 compatible block pointers in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_pointers(world)
    finally:
        world.close()
    sys.exit(bool(failures))
