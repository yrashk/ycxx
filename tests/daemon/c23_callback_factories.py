"""Automatic C23 callback initialization from a direct call across edits (#5057)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


# N3096 §§6.3.2.3, 6.5.2.2, 6.5.2.4, 6.7.6.3 and 6.7.10.
# The factory returns a null pointer for 0 and a callable pointer for 1.
# Each initializer must evaluate its argument exactly once.
HEADER = """typedef int (*Poll)(void);
int (*select_poll(int))();
"""
PROVIDER = """typedef int (*Poll)(void);
int sample(void) { return 29; }
Poll select_poll(int use)
{
    if (use) return sample;
    return nullptr;
}
"""
CALLER = """#include "poll.h"
int main(void)
{
    int next = 0;
    int (*pending)(void) = select_poll(next++);
    if (next != 1) return 1;
    if (pending) return 2;
    Poll saved = select_poll(next++);
    if (next != 2) return 3;
    if (!saved) return 4;
    return saved();
}
"""


def check(world, target, profile):
    flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    header = world.scope / 'poll.h'
    caller = world.scope / 'main.c'
    provider = world.scope / 'factory.c'

    def run(body, expected):
        use = valid(world, caller, CALLER, flags)
        implementation = valid(world, provider, body, flags)
        observe(world, target, profile, [caller, provider], expected)
        return use, implementation

    header.write_text(HEADER)
    original = run(PROVIDER, 29)
    pid = world.pid()
    changed = PROVIDER.replace('return 29;', 'return 53;')
    edited = run(changed, 53)
    assert edited[0] == original[0] and edited[1] != original[1], flags
    for wrong in (HEADER.replace('(int))()', '(int))(int)'), HEADER.replace('int (*select', 'long (*select')):
        header.write_text(wrong)
        check_error(world, caller, CALLER, flags, 'pending)(void) = select_poll', 'select_poll')
        header.write_text(HEADER)
        assert run(changed, 53) == edited, flags
    assert run(PROVIDER, 29) == original, flags
    world.same_daemon(f'C23 callback factory {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Callback checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.close()
    sys.exit(bool(failures))
