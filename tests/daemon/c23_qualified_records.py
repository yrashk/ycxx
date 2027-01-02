"""Native C23 tentative definitions and member qualifiers across header edits (#5042, #5043)."""

import os
import re
import sys

from c23_native_activation import execute
from c23_procedural_edits import edit
from c23_procedural_peers import warmup
from c23_structures import PROFILES
from c23_structures_peers import record_target
from process import Env, failures


# N3096 §§6.5.2.3, 6.5.1.1 and 6.9.2. The member and its enclosing
# object contribute qualifiers independently. No definition of probe is
# needed and taking the type of the address never reads a volatile value.
HEADER = """struct Item { int value; };
extern const struct Item item;
#define EXPECTED volatile int
"""
PROVIDER = """#include "item.h"
extern volatile struct Item probe;
static_assert(_Generic(&probe.value, EXPECTED *: 1, default: 0));

const struct Item item;
static_assert(_Generic(&item.value, const int *: 1, default: 0));
typedef union Cell { int value; } Cell;
const volatile Cell cell;
static_assert(_Generic(&cell.value, const volatile int *: 1, default: 0));
"""
OBSERVER = """extern "C" {
#include "item.h"
}
int main() { return item.value == 0 ? 0 : 1; }
"""


def check(world):
    target = record_target()
    pid = warmup(world, target)
    work = world.scope
    (work / 'provider.c').write_text(PROVIDER)
    (work / 'observer.cpp').write_text(OBSERVER)
    image = work / 'observe'
    # PARITY: by design: the Darwin driver supplies hosted startup.
    link = [] if target == 'arm64-apple-darwin' else ['-nostdlib']
    line = next(i for i, text in enumerate(PROVIDER.splitlines(), 1) if '&probe.value' in text)
    broken = HEADER.replace('int value;', 'const int value;')
    repaired = broken.replace('EXPECTED volatile int', 'EXPECTED const volatile int')

    def compare(profile, header, *, reject=False):
        edit(work / 'item.h', header)
        args = [f'--target={target}', '-nostdinc', f'-fcompat={profile}', *link,
                'provider.c', 'observer.cpp', '-o', image.name]
        results = []
        for env in (world.cold, world.daemon):
            image.unlink(missing_ok=True)
            rc, out, err = world.cxx(args, work, env, timeout=60)
            if reject:
                assert rc == 1 and not out and not image.exists(), (args, rc, out, err)
                assert re.search(rf'provider\.c:{line}:\d+: error:', err.decode()), err
                results.append(err)
            else:
                assert (rc, out, err) == (0, b'', b''), (args, rc, out, err)
                execute(image, 0)
                results.append(image.read_bytes())
        assert results[0] == results[1], (profile, header)
        return results[0]

    for profile in PROFILES:
        original = compare(profile, HEADER)
        compare(profile, broken, reject=True)
        compare(profile, repaired)
        assert compare(profile, HEADER) == original, profile
    world.same_daemon('C23 qualified records', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Qualified record checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check(world)
    finally:
        world.close()
    sys.exit(bool(failures))
