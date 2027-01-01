"""C23 unevaluated integer and fixed enum controllers across assertion edits (#5014)."""

import os
import sys

from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


SOURCE = """enum E : int { Zero };
enum E state;
static_assert(_Generic(state, int: 1));

void check(int arg)
{
    static_assert(_Generic(arg, int: 1));
    int local;
    static_assert(_Generic(local, int: 1, default: 0));
}
"""


def check_controllers(world):
    source = world.scope / 'controllers.c'
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            flags = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def accepted():
                result, _ = compile_pair(world, source, SOURCE, flags, syntax_only=True)
                assert result == (0, '', None), (flags, result)

            accepted()
            if pid is None:
                pid = world.pid()
            for name in ('state', 'arg', 'local'):
                # Leave the controller alone. Only the selected arm changes.
                arm = f'_Generic({name}, int: '
                assert SOURCE.count(arm + '1') == 1
                failed = SOURCE.replace(arm + '1', arm + '0')
                check_error(world, source, failed, flags, arm, '_Generic',
                            'static assertion failed', syntax_only=True)
                accepted()
            world.same_daemon(f'C23 generic controller types {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 generic controller checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_controllers(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
