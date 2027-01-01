"""C23 allocation sizes, pointer hiding and fixed-prefix copies across edits (#4972–4975)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


HEADER = """struct Packet { int id; double data[]; };
struct Opaque;
extern struct Opaque *p;
extern struct Packet *src;
void *allocate(unsigned long);
void release(void *);
"""
PROGRAM = """#include "packet.h"
struct Packet prefix;
struct Packet *dst;

int local_copy(void) {
    struct Packet *p = allocate(sizeof(*p) + sizeof(double));
    if (!p) return 1;
    struct Packet *q = allocate(sizeof(*q) + sizeof(double));
    if (!q) { release(p); return 2; }
    q->id = 17;
    *p = *q;
    release(q);
    release(p);
    return 0;
}

int global_copy(void) {
    if (!src) return 1;
    dst = allocate(sizeof(struct Packet) + 64);
    if (!dst) return 2;
    *dst = *src;
    release(dst);
    dst = 0;
    return 0;
}

void install(struct Packet *value) {
    dst = value;
}
"""


def check_allocations(world):
    source = world.scope / 'allocate.c'
    header = world.scope / 'packet.h'
    wider = HEADER.replace('int id;', 'int id; int count; int spare;')
    explicit = PROGRAM.replace('sizeof(*p)', 'sizeof(struct Packet)').replace('sizeof(*q)', 'sizeof(struct Packet)')
    frozen = HEADER.replace('int id;', 'const int id;')
    smaller = PROGRAM.replace('sizeof(double)', 'sizeof(float)')
    incomplete = ('#include "packet.h"\nint bad(void) {\n'
                  '    struct Opaque *p = allocate(sizeof(*p));\n    return 0;\n}\n')
    copy = ('#include "packet.h"\nstruct Packet *dst;\n'
            'void copy(void) { *dst = *src; }\n')
    functions = ('local_copy', 'global_copy', 'install')
    marks = marker_positions(PROGRAM, ('*p = *q;', '*dst = *src;'), line_start=True)
    assert len(marks) == 2 and explicit != PROGRAM and len({HEADER, wider, frozen}) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, size):
                binary, ir = check_valid(world, source, text, options, functions, marks, normalize_ir)
                objects = parse_storage(binary, target)
                check_symbol(objects, target, 'prefix', 8, size)
                check_storage(objects, target, 'dst', 8, 8, 0)
                assert 'p' not in objects and 'src' not in objects, options
                return binary, ir

            header.write_text(HEADER)
            before = valid(PROGRAM, 8)
            if pid is None:
                pid = world.pid()
            # The new local p hides the incomplete file-scope pointee even
            # in its own initializer. Neither sizeof may load a pointer.
            assert valid(explicit, 8) == before, options
            header.write_text(wider)
            after = valid(PROGRAM, 16)
            assert after[0] != before[0] and after[1]['install'] == before[1]['install'], options
            assert valid(explicit, 16) == after, options
            scalar = valid(smaller, 16)
            assert scalar[0] != after[0] and scalar[1]['global_copy'] == after[1]['global_copy'], options
            for text in (incomplete, '\n' + incomplete):
                check_error(world, source, text, options, 'sizeof(*p)', '(', 'C sizeof requires a complete object type', syntax_only=True)
            discard = PROGRAM.replace('install(struct', 'install(const struct')
            check_error(world, source, discard, options, 'dst = value;', 'value', syntax_only=True)
            header.write_text(frozen)
            check_error(world, source, copy, options, '*dst = *src;', '=',
                        'C structure assignment requires a modifiable destination')
            header.write_text(wider)
            assert valid(PROGRAM, 16) == after, options
            header.write_text(HEADER)
            assert valid(PROGRAM, 8) == before, options
            world.same_daemon(f'C23 record allocation in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 allocation checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_allocations(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
