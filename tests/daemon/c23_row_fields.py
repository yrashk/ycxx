"""C23 pointer-to-array member bounds across resident edits (#4924, #4925)."""

import os
import sys

from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair, marker_positions
from process import Env, failures


def check_fields(world):
    source = world.scope / 'fields.c'
    fixed = 'struct R { int (*row)[3]; };\n'
    block = 'void f(int width) {\n    ' + fixed + '}\n'
    variable = block.replace('[3]', '[width]')
    hidden = 'enum { width = 3 };\n' + variable
    visible = hidden.replace('int width', 'int other')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                (status, diagnostics, binary), _ = compile_pair(world, source, text, options, syntax_only=True)
                assert status == 0 and not diagnostics and binary is None, (options, text, diagnostics)

            def reject_variable(text):
                [(line, column)] = marker_positions(text, ('row',))
                location = f'{source.name}:{line}:{column}: error:'
                result, traces = compile_pair(world, source, text, options, syntax_only=True)
                status, diagnostics, binary = result
                assert status == 1 and binary is None, (options, text, diagnostics)
                assert any(location in msg and 'cannot have variably modified type' in msg
                           for msg in diagnostics.splitlines()), (options, text, diagnostics)
                for events in traces:
                    assert any(e.get('error_here') and e.get('errors') == diagnostics for e in events), events

            valid(fixed)
            if pid is None:
                pid = world.pid()
            valid(fixed.replace('[3]', '[5]'))
            check_error(world, source, fixed.replace('[3]', '[0]'), options, '[0]', '0',
                        'a C array bound must be positive', syntax_only=True)
            valid(fixed)

            # N3096 §§6.2.1, 6.7.2.1 and 6.7.6. The pointer inherits
            # variably modified type even though its own size is constant.
            valid(block)
            reject_variable(variable)
            valid(visible)
            # Only the parameter name changes. The field spelling stays identical.
            reject_variable(hidden)
            valid(visible)
            valid(block)
            world.same_daemon(f'C23 pointer-to-array fields in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_fields(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
