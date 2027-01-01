"""File-scope callback storage follows the visible target across edits (#4869)."""

import os
import sys

from c23_scalar_alignment import C_PROFILES, TARGETS, check_storage, check_symbol, require_placement
from c23_static_arrays import FIXTURES, check_error
from process import Env, failures


def check_callbacks(world):
    fixtures = FIXTURES / 'callback-storage'
    source = world.scope / 'slots.c'
    header = world.scope / 'api.h'
    original = (fixtures / 'provider.h').read_text()
    declarations = (fixtures / 'api.h').read_text()
    changed = original.replace('active = adjust;', 'active = &alternate;')
    missing = original.split('static int local_step(int n)\n')[0]
    assert missing != original and 'Action hidden = local_step;' in missing
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def placed(text):
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                assert 'declaration_only' not in objects
                for name in ('active', 'addressed', 'hidden', 'same_hidden'):
                    check_symbol(objects, target, name, 8, 8)
                for name in ('pending', 'zero', 'empty'):
                    check_storage(objects, target, name, 8, 8, 0)
                return binary

            header.write_text(declarations + 'int alternate(int);\n')
            before = placed(original)
            if pid is None:
                pid = world.pid()
            after = placed(changed)
            assert before != after, options
            header.write_text(declarations + 'int alternate(int, int);\n')
            check_error(world, source, changed, options, 'active = &alternate;', 'alternate', syntax_only=True)
            header.write_text(declarations)
            check_error(world, source, changed, options, 'active = &alternate;', 'alternate', syntax_only=True)
            check_error(world, source, missing, options, 'hidden = local_step;', 'local_step',
                        'used internal C function needs a definition in this translation unit', syntax_only=True)
            header.write_text(declarations + 'int alternate(int);\n')
            assert placed(changed) == after and placed(original) == before, options
            # N3096 §6.3.2.3. The same spelling stops being a null
            # pointer constant when just the header value changes.
            zero = original.replace('Action zero = 0;', 'Action zero = Zero;')
            header.write_text(declarations + 'enum { Zero = 0 };\n')
            nulls = placed(zero)
            header.write_text(declarations + 'enum { Zero = 1 };\n')
            check_error(world, source, zero, options, 'zero = Zero;', 'Zero', syntax_only=True)
            header.write_text(declarations + 'enum { Zero = 0 };\n')
            assert placed(zero) == nulls, options
            world.same_daemon(f'C23 callback storage in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_callbacks(world)
    finally:
        world.close()
    sys.exit(bool(failures))
