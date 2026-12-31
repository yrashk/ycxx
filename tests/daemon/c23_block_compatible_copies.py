"""Compatible shadowed C23 record copies and mismatched definition edits (#4897)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_copies(world):
    directory = FIXTURES / 'block-compatible-copies'
    source = world.scope / 'copies.c'
    provider = (directory / 'copies.h').read_text()
    larger = provider.replace('int x; int y;', 'int x; int y; int z;')
    fields = (directory / 'fields.reject.c').read_text()
    order = (directory / 'order.reject.c').read_text()
    tag = (directory / 'tag.reject.c').read_text()
    assert provider != larger
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=('initialize', 'assign')):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            before = valid(provider)
            if pid is None:
                pid = world.pid()
            assert valid(larger)[0] != before[0], options
            # Repair only the inner definition. Keep the same assignment or initializer.
            for text, bad, good, name, written, token in (
                (fields, 'unsigned int y;', 'int y;', 'fields', 'local = source;', 'source'),
                (order, 'int y; int x;', 'int x; int y;', 'order', 'source = local;', 'local'),
                (tag, 'struct Other', 'struct Pair', 'tags', 'local = source;', 'source'),
            ):
                repaired = text.replace(bad, good)
                assert repaired != text
                legal = valid(repaired, (name,))
                check_error(world, source, text, options, written, token, syntax_only=True)
                assert valid(repaired, (name,)) == legal, options
            assert valid(provider) == before, options
            world.same_daemon(f'C23 compatible block copies in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_copies(world)
    finally:
        world.close()
    sys.exit(bool(failures))
