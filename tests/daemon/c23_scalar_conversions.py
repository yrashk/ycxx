"""C23 scalar conversion operands and source spans before, during and after an edit (#4024)."""

import os
import re
import sys

from c23_static_arrays import (
    C_PROFILES, FIRST_PARAM, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir,
)
from process import Env, failures


SCALAR_CONVERSION_FUNCTIONS = ('scalar_signed', 'scalar_wide', 'scalar_narrow',
                               'scalar_pointer', 'scalar_logical', 'scalar_logical_size')


def check_scalar_conversion_ir(functions, step='add'):
    for name, ir in functions.items():
        if name == 'scalar_logical_size':
            continue  # Native execution checks sizeof the C expression against sizeof(int).
        values = {
            key: (kind, op, re.findall(r'%\d+', args))
            for key, kind, op, args in re.findall(r'^  (%\d+): (T\d+) = (\w+) ([^\n]+)', ir, re.M)
        }
        parameter_type = FIRST_PARAM.search(ir)[1]
        [branch] = re.findall(r'^  cond_br (%\d+) ', ir, re.M)
        truth, op, [operand] = values[branch]
        assert op == 'tobool' and values[operand][0] != truth, ir
        kind, op, args = values[operand]

        if name == 'scalar_pointer':
            [negation] = args
            assert op == 'iconv' and values[negation][:2] == (truth, 'xor'), ir
            [boolean, _] = values[negation][2]
            [pointer] = values[boolean][2]
            assert values[boolean][:2] == (truth, 'tobool') and values[pointer][:2] == (parameter_type, 'load'), ir
        elif name == 'scalar_narrow':
            assert op == 'load' and kind != parameter_type, ir
            [[source]] = [args for dst, operation, args in values.values()
                          if operation == 'iconv' and dst == kind]
            assert values[source][:2] == (parameter_type, 'load'), ir
        else:
            assert (kind, op) == (parameter_type, 'load'), ir

        if name == 'scalar_wide':
            [narrow_type] = {kind for kind, op, _ in values.values() if op == step}
            assert narrow_type not in (parameter_type, truth), ir
            [returned] = re.findall(r'^  ret %\d+, (%\d+)$', ir, re.M)
            result_type, op, [source] = values[returned]
            assert (result_type, op) == (parameter_type, 'iconv') and values[source][:2] == (narrow_type, 'load'), ir
        elif name == 'scalar_logical':
            [returned] = re.findall(r'^  ret %\d+, (%\d+)$', ir, re.M)
            result_type, op, [merged] = values[returned]
            assert (result_type, op) == (parameter_type, 'iconv'), ir
            assert re.search(rf'^\^\d+\(%\d+: !state, {merged}: {truth}\):$', ir, re.M), ir


def check_scalar_conversions(world):
    source = world.scope / 'scalar-conversions.c'
    original = (FIXTURES / 'scalar-conversion-sharing/conversions.h').read_text()
    edited = '\n' + original.replace('lane + 3U', 'lane - 3U')
    markers = ('while (value)', 'for (lane', 'if (lane)', 'if (!bytes)', 'return first &&')
    original_positions = marker_positions(original, markers, line_start=True)
    edited_positions = marker_positions(edited, markers, line_start=True)
    source.write_text('int warmup(void) { return 0; }\n')
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']
            before, original_ir = check_valid(world, source, original, options, SCALAR_CONVERSION_FUNCTIONS,
                                              original_positions, normalize_ir)
            check_scalar_conversion_ir(original_ir)
            after, edited_ir = check_valid(world, source, edited, options, SCALAR_CONVERSION_FUNCTIONS,
                                           edited_positions, normalize_ir)
            check_scalar_conversion_ir(edited_ir, 'sub')
            assert before != after and {name for name in original_ir if original_ir[name] != edited_ir[name]} == {
                'scalar_wide',
            }, options
            if profile == 'spec':
                for qualifier, result in (('volatile', 'body'), ('_Atomic', 'prototype')):
                    rejected = (f'\nint qualifier_boundary({qualifier} int value) {{\n'
                                '    while (value) value = 0;\n    return value;\n}\n')
                    check_error(world, source, rejected, options, f'{qualifier} int value', qualifier,
                                f'invalid or unsupported C function {result}', syntax_only=True)
            assert check_valid(world, source, original, options, SCALAR_CONVERSION_FUNCTIONS,
                               original_positions, normalize_ir) == (before, original_ir), options
            world.same_daemon(f'C23 scalar conversions in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_scalar_conversions(world)
    finally:
        world.close()
    sys.exit(bool(failures))
