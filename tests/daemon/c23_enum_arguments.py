"""C23 enum locals and nested calls with C and C++ consumers (#5023–5025)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


# Original witness by yrashk on #5019 (2027-01-01 22:17:20 UTC).
# The two consumers have identical bytes in the witness.
LEVEL = FIXTURES / 'level'
HEADER = (LEVEL / 'level.h').read_text()
PROVIDER = (LEVEL / 'provider.c').read_text()
CONSUMER = (LEVEL / 'consumer.c').read_text()


def check(world, target, profile):
    shared = ['-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    c = ['-std=c23', *shared]
    cpp = ['-std=c++26', *shared]
    header = world.scope / 'level.h'
    provider = world.scope / 'provider.c'
    consumers = ((world.scope / 'consumer.c', c), (world.scope / 'control.cpp', cpp))

    def run(bottom, text, expected):
        header.write_text(HEADER.replace('-32768', str(bottom)))
        body = valid(world, provider, PROVIDER, c)
        check_storage(parse_storage(body, target), target, 'initial', 2, 2, bottom & 0xffff)
        objects = [body]
        for path, flags in consumers:
            objects.append(valid(world, path, text, flags))
            observe(world, target, profile, [path, provider], expected)
        return objects

    original = run(-32768, CONSUMER, 0)
    pid = world.pid()
    # Changing just the header updates both the initializer and the nested
    # call. The old expectation fails first at widen_level(x).
    stale = run(-32767, CONSUMER, 2)
    assert all(a != b for a, b in zip(original, stale)), shared
    updated = CONSUMER.replace('-32768', '-32767')
    edited = run(-32767, updated, 0)
    assert edited[0] == stale[0], shared

    # Remove a name used only inside a nested call, then restore it without
    # touching either consumer. Both language branches must see the edit.
    header.write_text(HEADER.replace('-32768', '-32767').replace('High =', 'Upper ='))
    for path, flags in consumers:
        check_error(world, path, updated, flags, 'echo_level(High)', 'High')
    assert run(-32767, updated, 0) == edited, shared
    assert run(-32768, CONSUMER, 0) == original, shared
    world.same_daemon(f'C23 enum arguments {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Enum argument checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
