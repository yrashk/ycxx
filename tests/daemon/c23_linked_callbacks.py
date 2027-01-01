"""C23 linked callback calls track a header's table index and signature (#4871)."""

import os
import re
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


SOURCE = '''#include "api.h"
int direct(int n) {
    return active(n);
}
int selected(int n) {
    return table[PORT](n);
}
'''


def check_linked_calls(world):
    directory = FIXTURES / 'linked-callbacks'
    source = world.scope / 'dispatch.c'
    header = world.scope / 'api.h'
    declarations = (directory / 'api.h').read_text()
    original = declarations + '#define PORT 1\n'
    shifted = declarations + '#define PORT 2\n'
    invalid = shifted.replace('(*Hook)(int)', '(*Hook)(int, int)')
    marks = marker_positions(SOURCE, ('return active', 'return table'), line_start=True)
    assert len(marks) == 2 and invalid != shifted
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def valid(layout):
                header.write_text(layout)
                binary, functions = check_valid(world, source, SOURCE, options, ('direct', 'selected'),
                                                marks, normalize_ir)
                for ir in functions.values():
                    assert len(re.findall(r'\bcall_ind\b', ir)) == 1, ir
                    assert ' = global ' in ir and ' = load ' in ir, ir
                return binary, functions

            before = valid(original)
            if pid is None:
                pid = world.pid()
            after = valid(shifted)
            assert after[0] != before[0], options
            assert after[1]['direct'] == before[1]['direct'], options
            header.write_text(invalid)
            check_error(world, source, SOURCE, options, 'active(n)', ')', syntax_only=True)
            header.write_text(original)
            indexed = (directory / 'indexed.reject.c').read_text()
            check_error(world, source, indexed, options, 'table[i]()', ')', syntax_only=True)
            assert valid(original) == before, options
            world.same_daemon(f'C23 linked callback repair in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_linked_calls(world)
    finally:
        world.close()
    sys.exit(bool(failures))
