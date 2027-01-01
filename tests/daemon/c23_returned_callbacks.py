"""C23 functions returning callbacks across declarations, definitions and edits (#4964–4966)."""

import os
import platform
import re
import sys

from c23_native_activation import driver_image, execute
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, normalize_ir
from process import Env, failures


# N3096 §§6.2.7, 6.5.2.2 and 6.7.6.3. Use opposite spellings in each
# direction. Only the second argument list belongs to the returned function.
API = """typedef int (*Operation)(int);
int (*pick(void))(int);
Operation choose(int index);
#define BIAS 5
"""
PROVIDER = """#include "api.h"
int step(int n) { return n + BIAS; }
Operation pick(void) { return step; }
int (*choose(int index))(int) {
    if (index) return step;
    return nullptr;
}
"""
CALLER = """#include "api.h"
int main(void) {
    int index = 1;
    int a = pick()(7);
    int b = choose(index++)(11);
    if (index != 2) return 1;
    return a + b;
}
"""


def check_callbacks(world):
    header = world.scope / 'api.h'
    caller = world.scope / 'caller.c'
    provider = world.scope / 'provider.c'
    edited = API.replace('BIAS 5', 'BIAS 13')
    incompatible = edited.replace('pick(void))(int)', 'pick(void))(int, int)')
    wrong = PROVIDER.replace('if (index) return step;', 'if (index) return pick;')
    assert len({API, edited, incompatible}) == 3 and wrong != PROVIDER
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(layout, expected):
                header.write_text(layout)
                use = check_valid(world, caller, CALLER, options, ('main',), {}, normalize_ir)
                body = check_valid(world, provider, PROVIDER, options, ('step', 'pick', 'choose'), {}, normalize_ir)
                assert len(re.findall(r'\bcall_ind\b', use[1]['main'])) == 2, use[1]
                # PARITY: by design: execute the linked ELF on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', 'caller.o', 'provider.o'], image)
                    execute(image, expected)
                return use, body

            before = valid(API, 28)
            if pid is None:
                pid = world.pid()
            after = valid(edited, 44)
            assert after[0] == before[0] and after[1][0] != before[1][0], options
            check_error(world, provider, wrong, options, 'return pick;', 'pick')
            header.write_text(incompatible)
            check_error(world, provider, PROVIDER, options, 'Operation pick(void)', 'pick')
            for text in (CALLER, '\n' + CALLER.replace('pick()', '   pick()')):
                check_error(world, caller, text, options, '(7)', ')', syntax_only=True)
            assert valid(edited, 44) == after, options
            assert valid(API, 28) == before, options
            world.same_daemon(f'C23 returned callbacks in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 callback checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_callbacks(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
