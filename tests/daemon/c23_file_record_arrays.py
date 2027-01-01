"""File-scope C23 structure arrays and continuation after a designator (#4935)."""

import os
import platform
from struct import pack
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


PAIR = 'struct P { int x; int y; };\n'
WIDER = 'struct P { int x; int y; int z; };\n'
PROGRAM = """#include "pair.h"
static struct P rows[2] = {{1, 2}, {7, 9}, [1].y = 31, [0].y = 5, 11};
struct P shared[2] = {[0].x = 13, [1].y = 17};

int first(struct P *p)
{
    return p->x;
}

int main(void)
{
    return first(shared) + shared[1].y + rows[1].x + rows[1].y;
}
"""


def inspect(binary, target, wide, patched):
    objects = parse_storage(binary, target)
    # N3096 6.7.10. After [0].y, 11 goes to [1].x for a pair and
    # to [0].z for a triple. The previous [1].y designator survives.
    local = pack('<6i', 1, 5, 11, 7, patched, 0) if wide else pack('<4i', 1, 5, 11, patched)
    public = pack('<6i', 13, 0, 0, 0, 17, 0) if wide else pack('<4i', 13, 0, 0, 17)
    check_storage(objects, target, 'shared', 4, len(public), int.from_bytes(public, 'little'))
    # A private symbol need not preserve its source spelling.
    [rows] = [s for s in objects.values() if not s.external and s.contents and s.contents.startswith(local)]
    assert rows.alignment >= 4 and rows.offset % 4 == 0, rows
    if target == 'arm64-apple-darwin':
        assert rows.size >= len(local), rows
    else:
        assert rows.size == len(local), rows


def check_arrays(world):
    source = world.scope / 'rows.c'
    header = world.scope / 'pair.h'
    edited = PROGRAM.replace('[1].y = 31', '[1].y = 37')
    outside = edited.replace('[1].y = 37', '[2].y = 37')
    moved = '\n' + outside.replace('[2].y', '   [2].y')
    marks = marker_positions(PROGRAM, ('return ',), line_start=True)
    assert len(marks) == 2
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, wide, patched):
                binary, ir = check_valid(world, source, text, options, ('first', 'main'), marks, normalize_ir)
                inspect(binary, target, wide, patched)
                # PARITY: by design: execute the linked ELF on its matching native Linux host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, 13 + 17 + (7 if wide else 11) + patched)
                return binary, ir

            header.write_text(PAIR)
            before = valid(PROGRAM, False, 31)
            if pid is None:
                pid = world.pid()
            changed = valid(edited, False, 37)
            assert changed[0] != before[0], options
            header.write_text(WIDER)
            wider = valid(edited, True, 37)
            assert wider[0] != changed[0], options
            for text in (outside, moved):
                check_error(world, source, text, options, '[2].y', '2')
            assert valid(edited, True, 37) == wider, options
            header.write_text(PAIR)
            assert valid(edited, False, 37) == changed, options
            assert valid(PROGRAM, False, 31) == before, options
            world.same_daemon(f'C23 file-scope structure arrays in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_arrays(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
