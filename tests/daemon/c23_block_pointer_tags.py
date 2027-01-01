"""C23 block pointers use the visible tag or introduce one if absent (#4895)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_pointers(world):
    directory = FIXTURES / 'block-pointer-tags'
    source = world.scope / 'pointers.c'
    header = world.scope / 'outer.h'
    original = (directory / 'outer.h').read_text()
    moved = original.replace('int prefix; int payload;', 'int payload; int prefix;')
    repaired = original.replace('union Mode', 'struct Mode')
    provider = (directory / 'pointers.h').read_text()
    larger = provider.replace('int value;', 'int value; int extra;')
    functions = ('complete_struct', 'complete_union', 'visible', 'siblings')
    assert len({original, moved, repaired}) == 3 and provider != larger
    visible = (directory / 'visible.reject.c').read_text()
    opposite = (directory / 'opposite.reject.c').read_text()
    local = (directory / 'local.reject.c').read_text()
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
            for layout, text, changed in ((moved, provider, 'visible'), (original, larger, 'complete_struct')):
                header.write_text(layout)
                binary, ir = valid(text)
                assert binary != before[0], (options, changed)
                for name in functions:
                    if name != changed:
                        assert ir[name] == before[1][name], (options, name)
            check_error(world, source, visible, options, 'union Packet', 'Packet', syntax_only=True)
            check_error(world, source, opposite, options, 'struct Mode', 'Mode', syntax_only=True)
            header.write_text(repaired)
            valid(opposite, ('bad',))
            header.write_text(original)
            check_error(world, source, opposite, options, 'struct Mode', 'Mode', syntax_only=True)
            check_error(world, source, local, options, 'union Link', 'Link', syntax_only=True)
            check_error(world, source, incomplete, options, 'State item', 'item', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block pointer tags in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_pointers(world)
    finally:
        world.close()
    sys.exit(bool(failures))
