"""Required diagnostics for C23 object-like macro whitespace (N3096 §6.10.4p3, #3778)."""

import json
import os
import re
import sys

from process import Env, failures


MESSAGE = 'whitespace required after an object-like macro name'
PROFILES = ('spec', 'gcc', 'clang')


def arguments(source, profile, language='c', action='-E', flags=()):
    standard = 'c23' if language == 'c' else 'c++26'
    return ['-x', language, f'-std={standard}', f'-fcompat={profile}', *flags, action, source.name]


def compare(world, source, profile, language='c', action='-E', flags=()):
    args = arguments(source, profile, language, action, flags)
    cold = world.cxx(args, world.scope, world.cold)
    resident = world.cxx(args, world.scope, world.daemon)
    assert cold == resident, (args, cold, resident)
    return cold


def diagnose(outcome, source, column, severity, expected):
    code, out, err = outcome
    assert code == (severity == 'error') and out == expected, outcome
    if severity is None:
        assert not err, outcome
        return
    primary = [line for line in err.splitlines() if b': error:' in line or b': warning:' in line]
    assert primary == [f'{source.name}:1:{column}: {severity}: {MESSAGE}'.encode()], outcome


def check_modes(world, source):
    source.write_text('#define BRIGHT+2\nBRIGHT\n')
    expected = f'# 2 "{source.name}"\n+2\n'.encode()
    for profile in PROFILES:
        column = 9 if profile == 'gcc' else 15
        for flags, severity in (((), 'warning'), (('-pedantic',), 'warning'),
                                (('-pedantic-errors',), 'error'), (('-Werror',), 'error'),
                                (('-w', '-pedantic-errors'), None)):
            diagnose(compare(world, source, profile, flags=flags), source, column, severity, expected)
        assert compare(world, source, profile, language='c++', flags=('-pedantic-errors',)) == (
            0, expected, b'')


def check_reuse(world, source):
    source.write_text('#define BRIGHT+2\nint example(void) { return BRIGHT; }\n')
    expected = f'# 2 "{source.name}"\nint example(void) {{ return +2; }}\n'.encode()
    for profile in PROFILES:
        options = ['-v', '--trace-engine=json', *arguments(source, profile)]
        world.cxx(options, world.scope, world.daemon)
        reused = []
        for strict in (False, True, False):
            args = ['-pedantic-errors', *options] if strict else options
            status, out, err = world.cxx(args, world.scope, world.daemon)
            assert status == strict and out == expected, (profile, strict, status, out, err)
            records = [json.loads(line) for line in err.splitlines()]
            assert not any(row.get('kind') == 'Build' for row in records), records
            [count] = [int(match.group(1)) for row in records
                       if (match := re.search(r'(\d+) pp regions reused', row.get('note') or ''))]
            reused.append(count)
            [summary] = [row for row in records if 'exit_status' in row]
            column = 9 if profile == 'gcc' else 15
            severity = 'error' if strict else 'warning'
            assert summary['exit_status'] == strict and summary['diagnostics'].startswith(
                f'{source.name}:1:{column}: {severity}: {MESSAGE}\n'), summary
        assert reused[0] > 0 and reused[0] == reused[1] == reused[2], (profile, reused)


def check_draft_example(world, source):
    text = '#define const.member@$\nint example(void);\n'
    expected = f'# 2 "{source.name}"\nint example(void);\n'.encode()
    for profile in PROFILES:
        column = 9 if profile == 'gcc' else 14
        for edited, severity in ((text, 'error'), (text.replace('const.', 'const .'), None), (text, 'error')):
            incoming = source.with_suffix('.incoming')
            incoming.write_text(edited)
            incoming.replace(source)
            diagnose(compare(world, source, profile, flags=('-pedantic-errors',)),
                     source, column, severity, expected)


def check_semantic_boundary(world, source):
    # N3096 §6.7.10/5. Macro expansion supplies a constant, but adding
    # the function parameter makes the static initializer invalid.
    accepted = '#define VALUE 3\nint unchanged(int input) { static int saved = VALUE; return saved; }\n'
    rejected = accepted.replace('= VALUE;', '= input + VALUE;')
    column = rejected.splitlines()[1].rindex('input') + 1
    for profile in PROFILES:
        source.write_text(accepted)
        assert compare(world, source, profile, action='-fsyntax-only') == (0, b'', b''), profile
        source.write_text(rejected)
        status, output, diagnostics = compare(world, source, profile, action='-fsyntax-only')
        expected = f'{source.name}:2:{column}: error: C block static initializer requires an integer constant expression'.encode()
        assert status == 1 and not output and expected in diagnostics, (profile, status, output, diagnostics)
        source.write_text(accepted)
        assert compare(world, source, profile, action='-fsyntax-only') == (0, b'', b''), profile


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_modes(world, world.scope / 'macro.c')
        pid = world.pid()
        check_reuse(world, world.scope / 'reuse.c')
        check_draft_example(world, world.scope / 'header-example.c')
        check_semantic_boundary(world, world.scope / 'semantic.c')
        world.same_daemon('C23 preprocessing macro spacing', pid)
    finally:
        world.close()
    sys.exit(bool(failures))
