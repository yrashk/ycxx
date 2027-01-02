"""C23 function parameters across declaration and definition edits (#5029–5032)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid
from process import Env, failures


HEADER = """#ifdef __cplusplus
extern "C" {
#endif
typedef int Fn(int);
int apply(int (*op)(int), int);
#ifdef __cplusplus
}
#endif
"""
PROVIDER = """#include "api.h"
int apply(int op(int x), int x) { return op(x) + 2; }
"""
TYPE_CHECK = """#include "api.h"
static_assert(_Generic(&apply, int (*)(int (*)(int), int): 1, default: 0), "wrong callback");
int main(void) { return 0; }
"""
CALLER = """#include "api.h"
#ifdef __cplusplus
extern "C"
#endif
int scale(int n) { return 3 * n; }
int main(void) { return 50 + apply(scale, -4); }
"""


def check(world, target, profile):
    flags = ['-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    c = ['-std=c23', *flags]
    header = world.scope / 'api.h'
    provider = world.scope / 'provider.c'
    probe = world.scope / 'signature.c'
    consumers = ((world.scope / 'caller.c', c), (world.scope / 'control.cpp', ['-std=c++26', *flags]))

    def run(parameter, definition='int op(int x)'):
        header.write_text(HEADER.replace('int (*op)(int)', parameter))
        text = PROVIDER.replace('int op(int x)', definition)
        body, calls = check_valid(world, provider, text, c, ('apply',), {}, lambda ir: ir.count('call_ind'))
        assert calls['apply'] == 1, (flags, text, calls)
        # The unevaluated address must link without a definition of apply.
        objects = [body, valid(world, probe, TYPE_CHECK, c)]
        observe(world, target, profile, [probe], 0)
        for source, options in consumers:
            objects.append(valid(world, source, CALLER, options))
            observe(world, target, profile, [source, provider], 40)
        return objects

    # The inner x has prototype scope. The callback receives the outer x.
    original = run('int (*op)(int)')
    pid = world.pid()
    run('int op(int)', 'int (*op)(int)')
    run('int (int)', 'Fn op')
    alias = run('Fn')
    header.write_text(HEADER.replace('int (*op)(int)', 'Fn').replace('Fn(int)', 'Fn(void)'))
    check_error(world, provider, PROVIDER, c, 'apply(', 'apply')
    check_error(world, probe, TYPE_CHECK, c, 'static_assert(_Generic', '_Generic',
                'static assertion failed: wrong callback')
    assert run('Fn') == alias, flags
    assert run('int (*op)(int)') == original, flags
    world.same_daemon(f'C23 adjusted callbacks {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Callback checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
