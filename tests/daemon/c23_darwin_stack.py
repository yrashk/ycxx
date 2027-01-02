"""Darwin arm64 by-value record argument placement across profile switches (#5033)."""

import os
from pathlib import Path
import sys

from c23_static_arrays import TARGETS, compile_pair, normalize_ir
from process import Env, failures


PACKED = Path(__file__).with_name('c23_packed')
# After seven ints the four-byte record takes x7. The scalar and the
# twelve-byte record spill. After nine ints isolate the four-byte case
# with a trailing scalar, then use a whole eight-byte record as control.
# A twelve-byte record alone needs both x6 and x7. With only x7 left,
# AAPCS64 §6.8 spills the entire record and the following integer.
EDGES = """
struct Full { int a[2]; };

int after7(int a, int b, int c, int d, int e, int f, int g,
           struct First x, int mid, struct Last y, int end) {
    return g + x.a[0] + mid + y.a[2] + end;
}
int send7(void) {
    struct First x = {{11}};
    struct Last y = {{13, 17, 19}};
    return after7(1, 2, 3, 4, 5, 6, 7, x, 23, y, 29);
}
int fit6(int a, int b, int c, int d, int e, int f, struct Last y, int end) {
    return f + y.a[0] + y.a[1] + y.a[2] + end;
}
int send_fit6(void) {
    struct Last y = {{53, 59, 61}};
    return fit6(1, 2, 3, 4, 5, 6, y, 67);
}
int spill7(int a, int b, int c, int d, int e, int f, int g, struct Last y, int end) {
    return g + y.a[0] + y.a[1] + y.a[2] + end;
}
int send_spill7(void) {
    struct Last y = {{53, 59, 61}};
    return spill7(1, 2, 3, 4, 5, 6, 7, y, 67);
}
int narrow(int a, int b, int c, int d, int e, int f, int g, int h, int i,
           struct First x, int end) {
    return i + x.a[0] + end;
}
int send_narrow(void) {
    struct First x = {{31}};
    return narrow(1, 2, 3, 4, 5, 6, 7, 8, 9, x, 37);
}
int full(int a, int b, int c, int d, int e, int f, int g, int h, int i,
         struct Full x, int end) {
    return i + x.a[0] + x.a[1] + end;
}
int send_full(void) {
    struct Full x = {{41, 43}};
    return full(1, 2, 3, 4, 5, 6, 7, 8, 9, x, 47);
}
"""
MIXED = {'after7', 'send7', 'after8', 'send8', 'after9', 'send9', 'narrow', 'send_narrow',
         'spill7', 'send_spill7'}
FUNCTIONS = MIXED | {'full', 'send_full', 'fit6', 'send_fit6'}


def program():
    # Reuse the two mixed signatures from the reciprocal native peer runs.
    text = (PACKED / 'api.h').read_text() + '\n#ifdef __cplusplus\nextern "C" {\n#endif\n'
    text += (PACKED / 'provider.h').read_text()
    for prefix in (8, 9):
        caller = (PACKED / f'caller{prefix}.h').read_text()
        text += caller.replace('int main(', f'int send{prefix}(')
    return text + EDGES + '#ifdef __cplusplus\n}\n#endif\n'


def lowered(events):
    return {event['key']: normalize_ir(event['value']) for event in events
            if event.get('kind') == 'Lower' and event.get('key') in FUNCTIONS and event.get('value')}


def check(world, source, standard, target, text, pid):
    profiles = {}
    for profile in ('spec', 'gcc', 'clang', 'gcc', 'spec'):
        flags = [standard, '-nostdinc', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
        (status, diagnostics, obj), (cold, resident) = compile_pair(world, source, text, flags)
        assert status == 0 and not diagnostics and obj, (flags, diagnostics)
        if pid is None:
            pid = world.pid()
        # compile_pair checks byte-identical cold/resident results even when
        # a cache hit omits Lower. Compare only normalized L2 across profiles.
        values = lowered(cold)
        assert values.keys() == FUNCTIONS, (flags, values.keys())
        for name, value in lowered(resident).items():
            assert value == values[name], (flags, name, value, values[name])
        assert profiles.setdefault(profile, values) == values, flags
        world.same_daemon(f'stack argument placement {standard}/{target}/{profile}', pid)

    # Apple arm64 GCC packs a following int into the final half-slot.
    # For the after9 native probes the scalar offsets are 12 and 28
    # with GCC, 16 and 40 with Clang. The peer tests check physical ABI.
    assert profiles['spec'] == profiles['clang'], (standard, target)
    changed = {name for name in FUNCTIONS if profiles['spec'][name] != profiles['gcc'][name]}
    expected = MIXED if target == 'arm64-apple-darwin' else set()
    assert changed == expected, (standard, target, changed, expected)
    return pid


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Stack placement checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        text = program()
        pid = None
        for target in TARGETS:
            for name, standard in (('stack.c', '-std=c23'), ('stack.cpp', '-std=c++26')):
                pid = check(world, world.scope / name, standard, target, text, pid)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
