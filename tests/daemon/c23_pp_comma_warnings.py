"""Present evaluated C23 preprocessor commas through ordinary -E (#3754)."""

import json
import os
import re
import sys

from process import Env, failures


SOURCE = '#if (0, 1)\nint selected = 7;\n#else\nint selected = 8;\n#endif\n'
MESSAGE = 'comma operator in an evaluated C preprocessor expression'
OPTIONS = (
    ((), (None, None)),
    (('-Werror',), (None, None)),
    (('-Wpedantic',), ('warning', 'warning')),
    (('-pedantic',), ('warning', 'warning')),
    (('-pedantic-errors',), ('error', 'error')),
    (('-Wpedantic', '-Werror'), ('error', 'error')),
    (('-pedantic-errors', '-w'), (None, None)),
    (('-Wno-pedantic', '-pedantic-errors'), ('error', None)),
    (('-pedantic-errors', '-Wno-pedantic'), (None, None)),
    (('-Wno-error=pedantic', '-pedantic-errors'), ('error', 'warning')),
    (('-pedantic-errors', '-Wno-error=pedantic'), ('warning', 'warning')),
    (('-pedantic-errors', '-Wno-error'), ('error', 'error')),
    (('-Werror=pedantic',), ('error', 'error')),
)


def output_at(source, line, value):
    return f'# {line} "{source.name}"\nint selected = {value};\n'.encode()


def compare(env, source, language, profile, flags=(), action='-E'):
    standard = 'c23' if language == 'c' else 'c++26'
    args = ['-x', language, f'-std={standard}', f'-fcompat={profile}', *flags, action, source.name]
    cold = env.cxx(args, env.scope, env.cold)
    resident = env.cxx(args, env.scope, env.daemon)
    assert cold == resident, (args, cold, resident)
    return cold


def diagnostic(outcome, source, severity, line=1, column=7):
    expected = f'{source.name}:{line}:{column}: {severity}: {MESSAGE}'.encode()
    primary = [entry for entry in outcome[2].splitlines() if b': error:' in entry or b': warning:' in entry]
    assert outcome[0] == (severity == 'error') and primary == [expected], outcome


def check_commands(env, source):
    source.write_text(SOURCE)
    selected = output_at(source, 2, 7)
    fallback = output_at(source, 4, 8)
    for index, profile in enumerate(('gcc', 'clang')):
        for flags, expected in OPTIONS:
            severity = expected[index]
            outcome = compare(env, source, 'c', profile, flags)
            if severity:
                diagnostic(outcome, source, severity)
                assert outcome[1] == selected, (profile, flags, outcome)
            else:
                assert outcome == (0, selected, b''), (profile, flags, outcome)

    for flags in ((), ('-w',), ('-Wno-pedantic',)):
        outcome = compare(env, source, 'c', 'spec', flags)
        diagnostic(outcome, source, 'error')
        assert outcome[1] == fallback, (flags, outcome)

    for profile in ('spec', 'gcc', 'clang'):
        for condition in ('(0, 1)', '1 || (0, 1)', '1 ? 3 : (0, 1)'):
            source.write_text(SOURCE.replace('(0, 1)', condition))
            assert compare(env, source, 'c++', profile, ('-pedantic-errors',)) == (0, selected, b''), (profile, condition)
            if condition != '(0, 1)':
                assert compare(env, source, 'c', profile, ('-pedantic-errors',)) == (0, selected, b''), (profile, condition)
        accepted = 'int choose(void) { if (1) return 7; return 8; }\n'
        braced = accepted.replace('return 7;', '{ return 7; }')
        for valid in (accepted, braced):
            source.write_text(valid)
            assert compare(env, source, 'c', profile, action='-fsyntax-only') == (0, b'', b''), profile
        rejected = braced.replace('return 7;', 'return 7 + ;')
        source.write_text(rejected)
        status, output, diagnostics = compare(env, source, 'c', profile, action='-fsyntax-only')
        column = rejected.index(';') + 1
        expected = f'{source.name}:1:{column}: error: invalid or unsupported C expression'.encode()
        assert status == 1 and not output and expected in diagnostics, (profile, status, output, diagnostics)
        source.write_text(braced)
        assert compare(env, source, 'c', profile, action='-fsyntax-only') == (0, b'', b''), profile
    source.write_text(SOURCE)


def check_cached_promotion(env, source):
    for profile in ('gcc', 'clang'):
        args = ['-v', '--trace-engine=json', '-x', 'c', '-std=c23', f'-fcompat={profile}', '-E', source.name]
        # Take a warm baseline with presentation disabled, then change only warning policy.
        env.cxx(args, env.scope, env.daemon)
        reused = []
        for strict in (False, True, False):
            argv = ['-pedantic-errors', *args] if strict else args
            code, out, err = env.cxx(argv, env.scope, env.daemon)
            assert code == strict and out == output_at(source, 2, 7), (argv, code, out, err)
            records = [json.loads(line) for line in err.splitlines()]
            assert not any(row.get('kind') == 'Build' for row in records), records
            [count] = [int(match.group(1)) for row in records
                       if (match := re.search(r'(\d+) pp regions reused', row.get('note') or ''))]
            reused.append(count)
            [summary] = [row for row in records if 'exit_status' in row]
            assert summary['exit_status'] == strict
            if strict:
                assert f'{source.name}:1:7: error: {MESSAGE}' in summary['diagnostics'], summary
            else:
                assert not summary['diagnostics'], summary
        assert reused[0] > 0 and reused[0] == reused[1] == reused[2], (profile, reused)


def check_reachability_edits(env, source):
    source.write_text('#include "gate.h"\n' + SOURCE.replace('(0, 1)', 'TAKE && (0, 1)'))
    header = env.scope / 'gate.h'
    for profile in ('spec', 'gcc', 'clang'):
        before = None
        for live in (False, True, False):
            incoming = header.with_suffix('.incoming')
            incoming.write_text(f'#define TAKE {int(live)}\n')
            incoming.replace(header)
            outcome = compare(env, source, 'c', profile, ('-Wpedantic',))
            if live:
                intrinsic = profile == 'spec'
                diagnostic(outcome, source, 'error' if intrinsic else 'warning', 2, 15)
                assert outcome[1] == output_at(source, 5 if intrinsic else 3, 8 if intrinsic else 7), outcome
                assert compare(env, source, 'c++', profile, ('-pedantic-errors',)) == (
                    0, output_at(source, 3, 7), b'')
                assert compare(env, source, 'c', profile, ('-Wpedantic',)) == outcome
            else:
                assert outcome == (0, output_at(source, 5, 8), b'') and (before is None or outcome == before), outcome
                before = outcome


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        source = world.scope / 'condition.c'
        check_commands(world, source)
        pid = world.pid()
        check_cached_promotion(world, source)
        check_reachability_edits(world, source)
        world.same_daemon('C23 preprocessing comma warnings', pid)
    finally:
        world.close()
    sys.exit(bool(failures))
