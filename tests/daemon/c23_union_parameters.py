"""Tagged and typedef C23 union formals across nominal and layout edits (#4891)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_parameters(world):
    directory = FIXTURES / 'union-parameters'
    source = world.scope / 'parameters.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    larger = 'struct Payload { int lanes[6]; };\n' + original.replace(
        'int second;', 'int second; struct Payload block;')
    provider = (directory / 'provider.h').read_text()
    tagged = provider.replace('Alias ', 'union Token ')
    functions = ('update', 'peek', 'read_first', 'read_second', 'relay')
    value = (directory / 'value.reject.c').read_text()
    matched = value.replace('typedef union Right', 'typedef union Left')
    pointer = (directory / 'pointer.reject.c').read_text()
    shadow = (directory / 'shadow.reject.c').read_text()
    assert provider != tagged and value != matched and 'struct Payload block;' in larger
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names):
                marks = marker_positions(text, ('return ',))
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider, functions)
            if pid is None:
                pid = world.pid()
            assert valid(tagged, functions)[1] == before[1], options
            # Keep both active int members at offset zero while changing the by-value ABI.
            header.write_text(larger)
            assert valid(provider, functions)[0] != before[0], options
            header.write_text(original)
            repaired = valid(matched, ('consume',))
            check_error(world, source, value, options, 'consume(Alias item)', 'consume')
            assert valid(matched, ('consume',)) == repaired, options
            check_error(world, source, pointer, options, 'inspect(union Right', 'inspect')
            check_error(world, source, shadow, options, 'Alias item', 'Alias')
            assert valid(provider, functions) == before, options
            world.same_daemon(f'C23 tagged union parameters in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_parameters(world)
    finally:
        world.close()
    sys.exit(bool(failures))
