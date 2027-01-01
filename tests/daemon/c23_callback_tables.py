"""C23 callback table slots and signature edits across translation-unit rebuilds (#4870)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_tables(world):
    fixtures = FIXTURES / 'callback-tables'
    source = world.scope / 'tables.c'
    header = world.scope / 'api.h'
    declarations = (fixtures / 'api.h').read_text()
    original = (fixtures / 'provider.h').read_text()
    edited = original.replace('[7] = alternate', '[7] = imported')
    incompatible = declarations.replace('int alternate(int);', 'int alternate(int, int);')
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
                assert 'unused' not in objects, options
                check_storage(objects, target, 'vacant', 8, 24, 0)
                table = check_symbol(objects, target, 'hooks', 8, 64)
                assert table.contents is not None, options
                for slot in (1, 2, 3, 6):
                    assert table.contents[8 * slot:8 * (slot + 1)] == bytes(8), (options, slot)
                return binary

            header.write_text(declarations)
            before = placed(original)
            after = placed(edited)
            assert before != after, options
            header.write_text(incompatible)
            check_error(world, source, original, options, '[7] = alternate', 'alternate')
            header.write_text(declarations)
            assert placed(original) == before, options
            world.same_daemon(f'C23 callback table in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_tables(world)
    finally:
        world.close()
    sys.exit(bool(failures))
