"""Signed short enum calls through a shared, edited C23 header (#5019)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


HEADER = """enum Level : short;
typedef enum Level : short { Minimum = -32768, Low = -7, High = 13 } Reading;
enum Level echo(Reading);
"""
CALLER = """#include "level.h"
int main(void) {
    if (echo(Minimum) != -32768) return 1;
    if (echo(High) != 13) return 2;
    if (sizeof(Reading) == 2) return 64 + echo(Low);
    return 80 + echo(Low);
}
"""
PROVIDER = """#include "level.h"
Reading echo(enum Level value) { return value; }
"""


def check(world, target, profile):
    flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    header = world.scope / 'level.h'
    caller = world.scope / 'main.c'
    provider = world.scope / 'echo.c'

    def run(declarations, expected):
        header.write_text(declarations)
        use = valid(world, caller, CALLER, flags)
        body = valid(world, provider, PROVIDER, flags)
        observe(world, target, profile, [caller, provider], expected)
        return use, body

    original = run(HEADER, 57)
    pid = world.pid()
    # Make the width observable even on targets with identical call sequences.
    wide = run(HEADER.replace(': short', ': int'), 73)
    assert wide[0] != original[0], flags
    assert run(HEADER, 57) == original, flags
    changed = HEADER.replace('Low = -7', 'Low = -9')
    edited = run(changed, 55)
    assert edited[0] != original[0], flags

    # Change one slot at a time. Only the header changes, so the diagnostic
    # must appear and disappear at the unchanged definition in the provider.
    for conflict in (changed.replace('echo(Reading)', 'echo(int)'),
                     changed.replace('enum Level echo', 'int echo')):
        header.write_text(conflict)
        check_error(world, provider, PROVIDER, flags, 'echo(enum Level', 'echo')
        assert run(changed, 55) == edited, flags
    assert run(HEADER, 57) == original, flags
    world.same_daemon(f'C23 short enum calls {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Short enum checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
