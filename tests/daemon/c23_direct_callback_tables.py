"""Direct C callback arrays retain their declared extent across edits (#4874)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_tables(world):
    directory = FIXTURES / 'direct-callback-tables'
    source = world.scope / 'tables.c'
    header = world.scope / 'api.h'
    declarations = (directory / 'api.h').read_text()
    incompatible = declarations.replace('Hook table[3]', 'Hook table[4]')
    original = (directory / 'provider.h').read_text()
    edited = original.replace('local[2]', 'local[3]').replace('{fn, second}', '{fn, second, first}')
    assert declarations != incompatible and original != edited
    source.write_text('int warmup(void) { return 0; }\n')
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def placed(text):
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                assert 'absent' not in objects, options
                table = check_symbol(objects, target, 'table', 8, 24)
                assert table.contents is not None and table.contents[8:16] == bytes(8), options
                check_symbol(objects, target, 'locked', 8, 16)
                check_storage(objects, target, 'empty', 8, 16, 0)
                return binary

            header.write_text(declarations)
            before = placed(original)
            after = placed(edited)
            assert before != after, options
            header.write_text(incompatible)
            check_error(world, source, edited, options, '(*table[3])(int value)', 'table', syntax_only=True)
            header.write_text(declarations)
            assert placed(edited) == after and placed(original) == before, options
            world.same_daemon(f'C23 direct callback arrays in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_tables(world)
    finally:
        world.close()
    sys.exit(bool(failures))
