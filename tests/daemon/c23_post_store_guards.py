"""Returning C guards after a character-pointer null member store (#3920)."""

import os
import sys

from c23_static_arrays import (
    C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir,
)
from process import Env, failures


def check_post_store_guards(world):
    source = world.scope / 'guards.c'
    original = (FIXTURES / 'null-store-guards/ordered.run.c').read_text()
    store = '    service->message = 0;\n'
    second = '    if (code == 31) return -37;\n'
    assert original.count(store) == original.count(second) == 1
    moved = '\n' + original.replace(second, '').replace(store, second + store)
    invalid = original.replace('code == 31', 'unavailable == 31')
    source.write_text('int warmup(void) { return 0; }\n')
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()

    def valid(text, options):
        marks = marker_positions(text, ('if (', 'service->message', 'return code;'), line_start=True)
        assert len(marks) == 6, marks
        return check_valid(world, source, text, options, ('process_message',), marks, normalize_ir)

    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']
            before, original_ir = valid(original, options)
            after, moved_ir = valid(moved, options)
            assert after != before and moved_ir != original_ir, options
            check_error(world, source, invalid, options, 'unavailable == 31', 'unavailable',
                        'invalid or unsupported C expression')
            assert valid(original, options) == (before, original_ir), options
            world.same_daemon(f'C23 post-store guards in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_post_store_guards(world)
    finally:
        world.close()
    sys.exit(bool(failures))
