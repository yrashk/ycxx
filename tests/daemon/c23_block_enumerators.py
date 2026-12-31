"""Edit C23 and C++ block enumerators and restore hidden declarations (#4609)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, compile_pair
from process import Env, failures


def check_scopes(world):
    fixtures = FIXTURES / 'block-enumerators'
    header = world.scope / 'bounds.h'
    bounds = (fixtures / header.name).read_text()
    original = (fixtures / 'scope.h').read_text()
    edited = original.replace('Next + 1', 'Next + 5')
    escaped = (fixtures / 'escape.reject.c').read_text()
    header.write_text(bounds)
    warm = world.scope / 'scope.c'
    warm.write_text(original)
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', warm.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            for standard, suffix in (('c23', 'c'), ('c++26', 'cpp')):
                source = world.scope / f'scope.{suffix}'
                options = [f'-std={standard}', f'--target={target}', f'-fcompat={profile}']

                def valid(text):
                    (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
                    assert status == 0 and not diagnostics and binary, (options, diagnostics)
                    return binary

                header.write_text(bounds)
                before = valid(original)
                header.write_text(bounds.replace('Limit = 3', 'Limit = 7'))
                outer = valid(original)
                both = valid(edited)
                assert len({before, outer, both}) == 3, options
                # #4601's witness must reach the use following the closing brace.
                check_error(world, source, escaped, options, 'if (Hidden)', 'Hidden', syntax_only=True)
                assert valid(edited) == both, options
                header.write_text(bounds)
                assert valid(original) == before, options
                world.same_daemon(f'block enumerator repair in {standard}/{profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_scopes(world)
    finally:
        world.close()
    sys.exit(bool(failures))
