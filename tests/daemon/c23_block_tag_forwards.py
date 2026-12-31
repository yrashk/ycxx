"""C23 block tag declarations hide complete outer tags until scope exit (#4892)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_scopes(world):
    directory = FIXTURES / 'block-tag-forwards'
    source = world.scope / 'scope.c'
    header = world.scope / 'tags.h'
    original = (directory / 'tags.h').read_text()
    larger = original.replace('int y;', 'int y; int z;')
    provider = (directory / 'scope.h').read_text()
    stripped = provider.replace('union Packet;', '').replace('struct Flag;', '')
    conflict = (directory / 'conflict.reject.c').read_text()
    repaired = conflict.replace('union Local;', 'struct Local;')
    incomplete = (directory / 'incomplete.reject.c').read_text()
    hidden_union = (directory / 'union.reject.c').read_text()
    assert original != larger and provider != stripped and conflict != repaired
    functions = ('restore_struct', 'restore_union', 'opaque')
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
            # The tag-only declarations do not create storage or a runtime operation.
            assert valid(stripped)[1] == before[1], options
            header.write_text(larger)
            binary, ir = valid(provider)
            assert binary != before[0], options
            for name in ('restore_union', 'opaque'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            legal = valid(repaired, ('conflict',))
            check_error(world, source, conflict, options, 'union Local', 'Local', syntax_only=True)
            assert valid(repaired, ('conflict',)) == legal, options
            check_error(world, source, incomplete, options, 'Packet item', 'item', syntax_only=True)
            check_error(world, source, hidden_union, options, 'Flag item', 'item', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block tag forwards in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_scopes(world)
    finally:
        world.close()
    sys.exit(bool(failures))
