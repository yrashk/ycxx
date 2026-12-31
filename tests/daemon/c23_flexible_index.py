"""Edit C23 flexible member offsets and element qualifiers without changing the functions (#4866)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_flexible_index(world):
    fixtures = FIXTURES / 'flexible-index'
    source = world.scope / 'index.c'
    header = world.scope / 'tape.h'
    text = (fixtures / 'index.run.c').read_text()
    original = (fixtures / header.name).read_text()
    shifted = original.replace('int id;', 'long long id;').replace('unsigned char tag;', 'int tag;')
    locked = original.replace('int data[];', 'const int data[];')
    functions = ('read_word', 'write_word', 'read_byte', 'write_byte')
    marks = marker_positions(text, ('return p->', 'p->data[i++]', 'p->raw[i++]'), line_start=True)
    assert len(marks) == 4
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']
            header.write_text(original)
            before = check_valid(world, source, text, options, functions, marks, normalize_ir)
            if pid is None:
                pid = world.pid()
            # data moves from offset 4 to 8 and raw from 5 to 8. Neither has a bound.
            header.write_text(shifted)
            after = check_valid(world, source, text, options, functions, marks, normalize_ir)
            assert after[0] != before[0], options
            header.write_text(locked)
            check_error(world, source, text, options, 'p->data[i++] = value;', '=')
            header.write_text(original)
            assert check_valid(world, source, text, options, functions, marks, normalize_ir) == before, options
            world.same_daemon(f'C23 flexible member indexing in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_flexible_index(world)
    finally:
        world.close()
    sys.exit(bool(failures))
