"""C23 block declarations sharing linkage with a header and a later provider (#5051, #5061)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


HEADER = 'int sample(void);\nint *locate(void);\n'
REPEATED = 'int sample();\nint *locate();\n'
CONFLICT = REPEATED.replace('*locate', 'locate')
CALLER = """#include "prior.h"
int main(void)
{
    int sample(void), *locate(), (*slot)();
    slot = sample;
    if (slot() != 13) return 1;
    return *locate();
}
"""
PROVIDER = """int value = 37;
int sample(void) { return 13; }
int *locate(void) { return &value; }
"""


def check(world, target, profile):
    flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    header = world.scope / 'prior.h'
    caller = world.scope / 'caller.c'
    provider = world.scope / 'provider.c'

    def run(declarations):
        header.write_text(declarations)
        objects = valid(world, caller, CALLER, flags), valid(world, provider, PROVIDER, flags)
        observe(world, target, profile, [caller, provider], 37)
        return objects

    before = run(HEADER)
    pid = world.pid()
    compatible = run(REPEATED)
    # N3096 §§6.2.2 and 6.7.6.3. With the header empty, only the block
    # prototypes declare the two functions supplied by the other translation unit.
    block_only = run('')
    header.write_text(CONFLICT)
    check_error(world, caller, CALLER, flags, '*locate(),', 'locate')
    assert run('') == block_only, flags
    assert run(REPEATED) == compatible, flags
    assert run(HEADER) == before, flags
    world.same_daemon(f'C23 mixed prototype recovery {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Mixed declaration checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.close()
    sys.exit(bool(failures))
