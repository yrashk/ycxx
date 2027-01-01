"""Member alignment within block definitions and hidden enumerator edits (#4900)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_members(world):
    directory = FIXTURES / 'block-member-alignment'
    source = world.scope / 'members.c'
    header = world.scope / 'bounds.h'
    original = (directory / 'bounds.h').read_text()
    hidden = original.replace('N = 8', 'N = 4')
    provider = (directory / 'members.h').read_text()
    changed = provider.replace('N = 16', 'N = 8')
    functions = ('row', 'slot', 'tagless', 'cell')
    weak = (directory / 'weak.reject.c').read_text()
    bits = (directory / 'bits.reject.c').read_text()
    invalid = (directory / 'invalid.reject.c').read_text()
    mismatch = (directory / 'mismatch.reject.c').read_text()
    repaired = mismatch.replace('alignas(8) int x;', 'int x;')
    assert original != hidden and provider != changed and mismatch != repaired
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
            header.write_text(hidden)
            assert valid(provider) == before, options
            binary, ir = valid(changed)
            # Both layouts must reach the member reads. IR encodes field ordinals,
            # so the native offsets can change while normalized row IR stays equal.
            for row in (before[1]['row'], ir['row']):
                assert '/f1' in row and '/f2' in row and ' = load ' in row, (options, row)
            assert binary != before[0], options
            for name in ('slot', 'tagless', 'cell'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            check_error(world, source, weak, options, 'alignas(N)', 'alignas', syntax_only=True)
            check_error(world, source, bits, options, 'alignas(8)', 'alignas', syntax_only=True)
            check_error(world, source, invalid, options, 'alignas(3)', '3', syntax_only=True)
            check_error(world, source, mismatch, options, 'local = source', 'source', syntax_only=True)
            valid(repaired, ('mismatch',))
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block member alignment in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_members(world)
    finally:
        world.close()
    sys.exit(bool(failures))
