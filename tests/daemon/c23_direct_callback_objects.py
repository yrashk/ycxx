"""Direct callback objects and compatible pointer aliases across C23 edits (#4872)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_objects(world):
    directory = FIXTURES / 'direct-callback-objects'
    source = world.scope / 'callbacks.c'
    header = world.scope / 'api.h'
    original = (directory / 'provider.h').read_text()
    redirected = original.replace('= raise_value,', '= lower_value,')
    declarations = (directory / 'api.h').read_text()
    incompatible = declarations.replace('(*Operation)(int)', '(*Operation)(int, int)')
    assert original != redirected and declarations != incompatible
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                assert 'absent' not in objects, options
                for name in ('first', 'fixed', 'other'):
                    check_symbol(objects, target, name, 8, 8)
                for name in ('last', 'pending'):
                    check_storage(objects, target, name, 8, 8, 0)
                return binary

            header.write_text(declarations)
            before = valid(original)
            if pid is None:
                pid = world.pid()
            after = valid(redirected)
            assert before != after, options
            # The first direct declarator now conflicts with its extern alias.
            header.write_text(incompatible)
            check_error(world, source, redirected, options, '(*first)(int value)', 'first')
            header.write_text(declarations)
            assert valid(redirected) == after, options
            assert valid(original) == before, options
            world.same_daemon(f'C23 direct callback objects in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_objects(world)
    finally:
        world.close()
    sys.exit(bool(failures))
