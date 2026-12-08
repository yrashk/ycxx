"""Check macro arity messages and definition ranges in CLI, editor and trace output."""
import json
import os
import re
import sys

from diagnostics import terminal
from lsp import Editor
from process import Env
from trace_tui import Tui, plain_lines


DEFINITIONS = '#define ONE(x) x\n#define VAR(x, y, ...) (x + y)\n'
TOO_MANY = 'int x = ONE(1, 345);\n'
INCLUDE = '#include "definitions.hpp"\n'
MESSAGE = "macro 'ONE' expects 1 argument, but received 2"


def pp_stream_detail(env, source):
    stream = env.cxx(['--trace-engine=stream', '-ffreestanding', '-fsyntax-only', source], env.scope, env.cold)
    assert stream[0] == 1, stream
    lines = stream[2].decode().splitlines()
    origin = next(i for i, line in enumerate(lines) if f'Pp({source}) executed' in line and '← error here' in line)
    detail = []
    for line in lines[origin + 1:]:
        if not line.startswith(' '):
            break
        detail.append(line.strip())
    return stream, detail


def compile_cases(env):
    definition = env.scope / 'definitions.hpp'
    (env.scope / 'invocation.hpp').write_text(TOO_MANY)
    (env.scope / 'macro.cpp').write_text(INCLUDE + '#include "invocation.hpp"\nint y = unresolved;\n')
    flags = ['-ffreestanding', '-fsyntax-only', 'macro.cpp']
    for blank_lines in (0, 2):
        definition.write_text('\n' * blank_lines + DEFINITIONS)
        for execution in (env.cold, env.daemon):
            trace = env.cxx(['--trace-engine=json', *flags], env.scope, execution)
            assert trace[0] == 1, trace
            events = [json.loads(line) for line in trace[2].splitlines()]
            pp = [e for e in events if e.get('kind') == 'Pp' and e['outcome'] in ('executed', 'cutoff', 'reused')]
            assert any(e['outcome'] == 'reused' for e in pp), events
            assert any(e.get('error_here') for e in pp), events
            for event in pp:
                detail = event['errors']
                assert f'invocation.hpp:1:16: error: {MESSAGE}' in detail, event
                assert '1 | int x = ONE(1, 345);\n    |                ^~~' in detail, event
                assert f'definitions.hpp:{blank_lines + 1}:9: note: macro defined here' in detail, event
                assert '#define ONE(x) x' in detail and '[cpp.replace.general]' in detail, event
                assert '\x1b' not in detail, event
            assert any(e.get('kind') == 'TuFront' and 'macro defined here' in e.get('errors', '')
                       for e in events), events
        cold = env.cxx(flags, env.scope, env.cold)
        warm = env.cxx(flags, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        report = cold[2].decode()
        assert f'invocation.hpp:1:16: error: {MESSAGE}' in report and '^~~' in report, report
        assert f'definitions.hpp:{blank_lines + 1}:9: note: macro defined here' in report, report
        assert '[cpp.replace.general]' in report, report
        assert report.count(': error:') == 2 and "use of undeclared identifier 'unresolved'" in report, report

    stream, detail = pp_stream_detail(env, 'macro.cpp')
    assert any(line.endswith(f'invocation.hpp:1:16: error: {MESSAGE}') for line in detail), stream
    assert '|                ^~~' in detail, stream
    assert any(line.endswith('definitions.hpp:3:9: note: macro defined here') for line in detail), stream

    (env.scope / 'literal.cpp').write_text('#if 0\n"skipped\n#endif\nint value;\n')
    trace = env.cxx(['--trace-engine=json', '-ffreestanding', '-fsyntax-only', 'literal.cpp'], env.scope, env.cold)
    events = [json.loads(line) for line in trace[2].splitlines()]
    assert trace[0] == 1, trace
    assert any(e.get('kind') == 'Pp' and e.get('error_here')
               and 'literal.cpp:2:1: error: missing terminating "' in e.get('errors', '')
               and '2 | "skipped\n    | ^~~~~~~~' in e.get('errors', '') for e in events), events

    stream, detail = pp_stream_detail(env, 'literal.cpp')
    assert 'literal.cpp:2:1: error: missing terminating " character' in detail, stream
    assert '2 | "skipped' in detail and '| ^~~~~~~~' in detail, stream

    (env.scope / 'warning.cpp').write_text('#warning inspect configuration\nint value;\n')
    trace = env.cxx(['--trace-engine=json', '-ffreestanding', '-fsyntax-only', '-Werror', 'warning.cpp'],
                    env.scope, env.cold)
    events = [json.loads(line) for line in trace[2].splitlines()]
    assert trace[0] == 1 and any(e.get('kind') == 'Pp' for e in events), trace
    assert not any(e.get('kind') == 'Pp' and e.get('errors') for e in events), events
    assert any(e.get('kind') == 'TuFront' and ': error: inspect configuration' in e.get('errors', '')
               for e in events), events
    (env.scope / 'macro.cpp').write_text(INCLUDE + 'int y = VAR(1);\n')
    failed = env.cxx(flags, env.scope, env.daemon)
    assert failed[0] == 1 and b"macro 'VAR' expects at least 2 arguments, but received 1" in failed[2], failed
    (env.scope / 'macro.cpp').write_text(INCLUDE + 'static_assert(VAR(1, 2) == ONE(3));\n')
    assert env.cxx(flags, env.scope, env.daemon) == (0, b'', b'')



def argument_count_variants(env):
    scope = env.scope.resolve()
    unit = scope / 'counts.cpp'
    source = ('#define ONE(x) x\n'
              '#define VAR(x, y, ...) (x + y)\n'
              '#define FIXED(x, y) (x - y)\n'
              'int too_many_empty = ONE(1,);\n'
              'int too_few_variadic = VAR(1);\n'
              'int too_few_fixed = FIXED(1);\n')
    cases = (
        (4, 28, 1, 1, "macro 'ONE' expects 1 argument, but received 2"),
        (5, 24, 3, 2, "macro 'VAR' expects at least 2 arguments, but received 1"),
        (6, 21, 5, 3, "macro 'FIXED' expects 2 arguments, but received 1"),
    )
    unit.write_text(source)
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', unit.name]

    def underline(column, width):
        return '| ' + ' ' * (column - 1) + '^' + '~' * (width - 1)

    def read_reports(report):
        lines = report.splitlines()
        for line, column, width, definition, message in cases:
            headline = f'counts.cpp:{line}:{column}: error: {message}'
            index = lines.index(headline)
            assert lines[index + 2].strip() == underline(column, width), report
            assert lines[index + 3] == f'counts.cpp:{definition}:9: note: macro defined here', report
        assert report.count('[cpp.replace.general]') == len(cases), report

    for execution in (env.cold, env.daemon):
        status, stdout, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
        assert status == 1 and not stdout, stderr
        events = [json.loads(line) for line in stderr.splitlines()]
        [final] = [event for event in events if 'exit_status' in event]
        [origin] = [event for event in events if event.get('kind') == 'Pp' and event['outcome'] == 'executed' and event.get('error_here')]
        read_reports(origin['errors'])
        code, output, plain = env.cxx(flags, scope, execution)
        assert code == 1 and not output and plain.decode() == final['diagnostics'], (plain, final)
        read_reports(plain.decode())

    status, colored = terminal(env, flags)
    assert status == 1 and colored.count(b'\x1b[1;31merror') == len(cases), colored
    assert colored.count(b'\x1b[1;36mnote') == len(cases), colored

    editor = Editor(env, scope)
    try:
        editor.open(unit, source)
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                             and m['params']['uri'] == unit.as_uri(), 'macro argument count variants')
        diagnostics = [d for d in report['params']['diagnostics'] if d.get('code') == 'pp.macro_arity']
        assert len(diagnostics) == len(cases), diagnostics
        for diagnostic, (line, column, width, definition, message) in zip(diagnostics, cases):
            assert diagnostic['message'] == message, diagnostic
            assert diagnostic['range'] == {'start': {'line': line - 1, 'character': column - 1},
                                           'end': {'line': line - 1, 'character': column + width - 1}}, diagnostic
            [note] = diagnostic['relatedInformation']
            assert note['location']['uri'] == unit.as_uri(), note
            assert note['location']['range']['start'] == {'line': definition - 1, 'character': 8}, note
    finally:
        assert editor.finish() == 0

    tui = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(50, 310),
              command=['cxx', '--trace-engine=interactive', *flags])
    try:
        assert tui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        tui.send(b'x')

        def counts_visible(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            rows = [row.strip() for row in plain_lines(pane)]
            return ('Pp' in rows
                    and all(any(f'counts.cpp:{line}:{column}:' in row and message in row and '\x1b[1;31m' in row
                                for row in pane)
                            and any(actual == underline(column, width) and '\x1b[1;31m' in styled
                                    for actual, styled in zip(rows, pane))
                            and any(f'counts.cpp:{definition}:9:' in row and '\x1b[1;36m' in row
                                    for row in pane)
                            for line, column, width, definition, message in cases))

        assert tui.read_until(counts_visible, timeout=15), plain_lines(tui.last_frame())
    finally:
        tui.send(b'q')
        status, cooked = tui.wait()
        os.close(tui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def nested_recovery(env):
    source = ("#define BAD(x, y) x\n"
              "#define WRAP(x) x\n"
              "#define RELAY(x) WRAP(x)\n"
              "int wrapped = WRAP(BAD(2));\n"
              "int relayed = RELAY(BAD(2) + BAD);\n"
              "int independent = BAD + missing;\n"
              "int direct = BAD(3);\n")
    unit = env.scope / 'nested.cpp'
    unit.write_text(source)
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', unit.name]
    arity = "macro 'BAD' expects 2 arguments, but received 1"
    undeclared = "use of undeclared identifier 'BAD'"

    def check_report(report):
        errors = [line for line in report.splitlines() if ': error: ' in line]
        assert len(errors) == 6, report
        assert [line for line in errors if arity in line] == [
            f'nested.cpp:{at}: error: {arity}' for at in ('4:20', '5:21', '7:14')
        ], report
        assert [line for line in errors if undeclared in line] == [
            f'nested.cpp:{at}: error: {undeclared}' for at in ('5:15', '6:19')
        ], report
        assert "nested.cpp:6:25: error: use of undeclared identifier 'missing'" in errors, report

    for execution in (env.cold, env.daemon):
        traced = env.cxx(['--trace-engine=json', *flags], env.scope, execution)
        assert traced[0] == 1 and not traced[1], traced
        events = [json.loads(line) for line in traced[2].splitlines()]
        [front] = [event for event in events if event.get('kind') == 'TuFront' and event.get('errors')]
        [final] = [event for event in events if 'exit_status' in event]
        plain = env.cxx(flags, env.scope, execution)
        assert plain[0] == 1 and not plain[1], plain
        check_report(plain[2].decode())
        assert front['errors'] == final['diagnostics'] == plain[2].decode(), (front, final, plain)
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31m^~~' in colored and b'\x1b[1;36mnote' in colored, colored

    editor = Editor(env, env.scope.resolve())
    try:
        editor.open(unit.resolve(), source)
        data = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                           and m['params']['uri'] == unit.resolve().as_uri(), 'nested macro arity diagnostics')
        diagnostics = data['params']['diagnostics']
        assert [d['range']['start'] for d in diagnostics if d.get('code') == 'pp.macro_arity'] == [
            {'line': line, 'character': column} for line, column in ((3, 19), (4, 20), (6, 13))
        ], diagnostics
        assert sum(d['message'] == undeclared for d in diagnostics) == 2, diagnostics
        assert any(d['message'] == "use of undeclared identifier 'missing'" for d in diagnostics), diagnostics
    finally:
        assert editor.finish() == 0

    tui = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(48, 240),
              command=['cxx', '--trace-engine=interactive', *flags])
    try:
        assert tui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        tui.send(b'x')

        def nested_arity_visible(out):
            panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
            return ('Pp' in [line.strip() for line in plain_lines(panes)]
                    and any('nested.cpp:4:20' in line and arity in line and '\x1b[1;31m' in line for line in panes)
                    and any('macro defined here' in line and '\x1b[1;36m' in line for line in panes))

        assert tui.read_until(nested_arity_visible, timeout=15), plain_lines(tui.last_frame())
    finally:
        tui.send(b'q')
        status, cooked = tui.wait()
        os.close(tui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
    _, restored_screen, final_report = tui.out.rpartition(b'\x1b[?1049l')
    assert restored_screen, tui.out
    check_report('\n'.join(plain_lines(final_report.decode().splitlines())))


def preprocessor_only(env):
    definition = env.scope / 'definitions.hpp'
    (env.scope / 'macro.cpp').write_text(INCLUDE + '#line 84 "logical.cpp"\n' + TOO_MANY + 'int still_printed;\n')
    flags = ['-ffreestanding', '-E', 'macro.cpp']
    headline = f'logical.cpp:84:16: error: {MESSAGE}'.encode()
    for blank_lines in (0, 2):
        definition.write_text('\n' * blank_lines + DEFINITIONS)
        cold = env.cxx(flags, env.scope, env.cold)
        warm = env.cxx(flags, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        _, stdout, report = cold
        assert b'int still_printed;' in stdout and b'error:' not in stdout, cold
        assert report.splitlines()[0] == headline, report
        assert b'3 | int x = ONE(1, 345);\n' in report and b'|                ^~~\n' in report, report
        note = f'definitions.hpp:{blank_lines + 1}:9: note: macro defined here'.encode()
        assert note in report and b'#define ONE(x) x' in report and b'[cpp.replace.general]' in report, report

    plain = env.cxx([*flags, '-fdiagnostics-plain-output'], env.scope, env.cold)
    assert plain == (1, stdout, headline + b'\n'), plain
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31m^~~' in colored and b'\x1b[1;36mnote' in colored, colored

    (env.scope / 'macro.cpp').write_text(TOO_MANY)
    command_line = env.cxx([*flags, '-DONE(x)=x'], env.scope, env.cold)
    assert command_line[0] == 1 and b'^~~' in command_line[2], command_line
    assert b'macro defined here' not in command_line[2], command_line

    (env.scope / 'directives.cpp').write_text('#pragma once\n#warning demo configuration\nint visible;\n')
    warning_flags = ['-ffreestanding', '-E', 'directives.cpp']
    warning = env.cxx(warning_flags, env.scope, env.cold)
    assert warning[0] == 0 and b'int visible;' in warning[1], warning
    assert b": warning: '#pragma once' is ignored in the primary source file" in warning[2], warning
    assert b'1 | #pragma once' in warning[2] and b'remove it if this file is never included' in warning[2], warning
    assert b': warning: demo configuration' in warning[2] and b'2 | #warning demo configuration' in warning[2], warning
    promoted = env.cxx([*warning_flags, '-Werror'], env.scope, env.daemon)
    assert promoted == (1, warning[1], warning[2].replace(b': warning:', b': error:')), promoted
    suppressed = env.cxx([*warning_flags, '-w'], env.scope, env.daemon)
    assert suppressed == (0, warning[1], b''), suppressed


def preprocessor_trace(env):
    errors = 'preprocess-errors.cpp'
    warnings = 'preprocess-warning.cpp'
    success = 'preprocess-success.cpp'
    missing = 'preprocess-missing.cpp'
    (env.scope / errors).write_text('int before;\n#error first failure\n#error second failure\nint after;\n')
    (env.scope / warnings).write_text('#warning configuration notice\nint still_visible;\n')
    (env.scope / success).write_text('int independent;\n')
    flags = ['-ffreestanding', '-E']
    failure_args = [*flags, errors, missing, success]
    readable = env.cxx([*flags, errors], env.scope, env.cold)
    absent = env.cxx([*flags, missing], env.scope, env.cold)
    failed_sources = [(errors, readable[2].decode()), (missing, absent[2].decode())]
    assert readable[0] == absent[0] == 1 and b'error: first failure' in readable[2], failed_sources
    assert b'error: second failure' in readable[2] and b'cannot read' in absent[2], failed_sources

    def check_json(args, status, expected):
        reference = env.cxx(args, env.scope, env.cold)
        assert reference[0] == status, reference
        for execution in (env.cold, env.daemon):
            traced = env.cxx(['--trace-engine=json', *args], env.scope, execution)
            records = [json.loads(line) for line in traced[2].splitlines()]
            [final] = [record for record in records if 'exit_status' in record]
            owners = [record for record in records if record.get('error_here')]
            assert traced[:2] == reference[:2] and final['exit_status'] == status, final
            assert final['diagnostics'].encode() == reference[2], final
            assert all(o['kind'] == 'Preprocess' and o['outcome'] == 'failed' for o in owners), owners
            assert [(o['key'], o['errors']) for o in owners] == expected, owners
            for origin in owners:
                if origin['key'] == missing:
                    assert 'span' not in origin, origin
                else:
                    assert origin['span']['file'] == origin['key'], origin
        return reference

    failed = check_json(failure_args, 1, failed_sources)
    assert all(decl in failed[1] for decl in (b'int before;', b'int after;', b'int independent;')), failed
    clean = check_json([*flags, success], 0, [])
    assert b'int independent;' in clean[1] and not clean[2], clean
    warning = check_json([*flags, warnings], 0, [])
    assert b'warning: configuration notice' in warning[2], warning
    promoted = warning[2].decode().replace(': warning:', ': error:')
    assert check_json([*flags, '-Werror', warnings], 1, [(warnings, promoted)])[1] == warning[1]
    plain = check_json([*flags, '-fdiagnostics-plain-output', errors], 1, failed_sources[:1])
    assert plain[1] == readable[1] and len(plain[2].splitlines()) == 2 and b'^' not in plain[2], plain

    streamed = env.cxx(['--trace-engine=stream', *flags, errors], env.scope, env.cold)
    lines = streamed[2].decode().splitlines()
    [origin] = [i for i, line in enumerate(lines) if f'Preprocess({errors}) failed' in line and '← error here' in line]
    report_lines = readable[2].decode().splitlines()
    assert streamed[:2] == readable[:2], streamed
    assert [line.strip() for line in lines[origin + 1:origin + 1 + len(report_lines)]] == [
        line.strip() for line in report_lines], streamed

    for source, options, colored_rows, plain_rows in (
        (errors, (), (f'{errors}:2:2: error: first failure', f'{errors}:3:2: error: second failure', '    |  ^~~~~'),
         ('2 | #error first failure', '3 | #error second failure')),
        (missing, (), (f"ycxx: error: cannot read '{missing}'",), ()),
        (warnings, ('-Werror',), (f'{warnings}:1:2: error: configuration notice', '    |  ^~~~~~~'),
         ('1 | #warning configuration notice',)),
    ):
        status, report = terminal(env, [*flags, *options, source])
        assert status == 1 and b'\x1b[1;31merror\x1b[0m' in report, report
        trace = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(36, 260),
                    command=['cxx', '--trace-engine=interactive', *flags, *options, source])

        def selected(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            visible = [row.strip() for row in plain_lines(pane)]
            return ('Preprocess' in visible and all(row in visible for row in plain_rows)
                    and all(any(f'\x1b[1;31m{wanted}\x1b[0m' in row for row in pane) for wanted in colored_rows))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(selected, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    trace = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(36, 260),
                command=['cxx', '--trace-engine=interactive', *flags, warnings])

    def completed_without_events(out):
        rows = [row.strip() for row in plain_lines(Tui.frame_of(out))]
        return (out.endswith(b'\x1b[?25l') and any('the build has ended' in row for row in rows)
                and any(row.startswith('0 events,') for row in rows))

    try:
        assert trace.read_until(completed_without_events, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)
    _, restored, output = trace.out.rpartition(b'\x1b[?1049l')
    assert restored and b'\x1b[1;33mwarning\x1b[0m: configuration notice' in output, output
    assert b'int still_visible;' in output, output


def editor_case(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope)
    header = scope / 'definitions.hpp'
    unit = scope / 'editor.cpp'
    editor.open(header, DEFINITIONS)
    editor.open(unit, INCLUDE + TOO_MANY)
    message = editor.wait(
        lambda m: m.get('method') == 'textDocument/publishDiagnostics' and m['params']['uri'] == unit.as_uri(),
        'macro arity diagnostic with a related definition')
    [error] = [d for d in message['params']['diagnostics'] if d.get('code') == 'pp.macro_arity']
    column = TOO_MANY.index('345')
    assert error['range'] == {
        'start': {'line': 1, 'character': column},
        'end': {'line': 1, 'character': column + len('345')},
    }, error
    [note] = error['relatedInformation']
    assert note['location']['uri'] == header.as_uri(), note
    assert note['location']['range']['start'] == {'line': 0, 'character': 8}, note
    assert editor.finish() == 0


def missing_headers(env):
    scope = env.scope.resolve()
    wrapper = scope / 'wrapper'
    fallback = scope / 'fallback'
    wrapper.mkdir()
    fallback.mkdir()
    (wrapper / 'chain.hpp').write_text('#include_next <chain.hpp>\n')
    absolute = f'"{scope / "absolute.hpp"}"'
    search = 'no readable header was found in the include search path'
    include_help = 'check the header name and file permissions. If the build omits its directory, add it with -I'
    cases = (
        ('angle.cpp', '#include <vendor.hpp>\n', 'angle.cpp', 1, '<vendor.hpp>', '<vendor.hpp>', search,
         'pp.include_not_found', include_help),
        ('quoted.cpp', '#include "generated.hpp"\n', 'quoted.cpp', 1, '"generated.hpp"', '"generated.hpp"', search,
         'pp.include_not_found', include_help),
        ('expanded.cpp', '#define HEADER <vendor.hpp>\n#include HEADER\n', 'expanded.cpp', 2, 'HEADER', '<vendor.hpp>', search,
         'pp.include_not_found', include_help),
        ('argument.cpp', '#define PICK(h) h\n#include PICK(<vendor.hpp>)\n', 'argument.cpp', 2,
         '<vendor.hpp>', '<vendor.hpp>', search, 'pp.include_not_found', include_help),
        ('quoted-argument.cpp', '#define PICK(h) h\n#include PICK("generated.hpp")\n', 'quoted-argument.cpp', 2,
         '"generated.hpp"', '"generated.hpp"', search, 'pp.include_not_found', include_help),
        ('invocation.cpp', '#define PICK() <vendor.hpp>\n#include PICK()\n', 'invocation.cpp', 2,
         'PICK()', '<vendor.hpp>', search, 'pp.include_not_found', include_help),
        ('reordered.cpp', '#define ID(h) h\n#define REV(a,b,c) ID(c b a)\n#include REV(>,vendor.hpp,<)\n',
         'reordered.cpp', 3, 'REV(>,vendor.hpp,<)', '<vendor.hpp>', search, 'pp.include_not_found', include_help),
        ('absolute.cpp', f'#include {absolute}\n', 'absolute.cpp', 1, absolute, absolute,
         'cannot open the header at the absolute path', 'pp.include_absolute_not_readable',
         'check that this absolute path names a readable file'),
        ('next.cpp', '#include <chain.hpp>\n', 'wrapper/chain.hpp', 1, '<chain.hpp>', '<chain.hpp>',
         '#include_next found no readable header later in the include search', 'pp.include_next_not_found',
         'check the include directory order and make the next copy of the header available'),
    )
    include_paths = ['--target=x86_64-linux-gnu', '-Iwrapper', '-Ifallback']
    # A directory with the correct name is as unusable as an absent file.
    (scope / 'generated.hpp').mkdir()
    editor = Editor(env, scope)
    try:
        for name, source, site, line, written, header, cause, code, help_text in cases:
            unit = scope / name
            unit.write_text(source)
            line_text = (scope / site).read_text().splitlines()[line - 1]
            column = line_text.index(written)
            headline = f'{site}:{line}:{column + 1}: error: {cause}: {header}'
            underline = '^' + '~' * (len(written) - 1)
            flags = [*include_paths, '-fsyntax-only', name]
            preprocess_flags = [*include_paths, '-E', name]
            cold = env.cxx(flags, scope, env.cold)
            assert env.cxx(flags, scope, env.daemon) == cold and cold[0] == 1, cold
            for execution in (env.cold, env.daemon):
                status, output, stderr = env.cxx(preprocess_flags, scope, execution)
                assert status == 1 and stderr == cold[2], stderr
                traced = env.cxx(['--trace-engine=json', *preprocess_flags], scope, execution)
                records = [json.loads(row) for row in traced[2].splitlines()]
                [final] = [record for record in records if 'exit_status' in record]
                [preprocess] = [record for record in records if record.get('error_here')]
                assert preprocess['kind'] == 'Preprocess' and preprocess['key'] == name, preprocess
                assert traced[:2] == (status, output) and final['exit_status'] == status, final
                assert final['diagnostics'].encode() == stderr, final
                assert preprocess['errors'] == final['diagnostics'], preprocess
            report = cold[2].decode()
            assert report.startswith(headline + '\n') and f'| {line_text}\n' in report, report
            assert f'| {" " * column}{underline}\n' in report and f'help: {help_text}' in report, report
            if code != 'pp.include_next_not_found':
                assert '[cpp.include]' in report, report

            for front in (flags, preprocess_flags):
                status, colored = terminal(env, front)
                assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;32mhelp' in colored, colored
                assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == cold[2], colored
            for execution, owner in ((env.cold, 'Pp'), (env.daemon, 'Build')):
                status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
                records = [json.loads(row) for row in stderr.splitlines()]
                [origin] = [event for event in records if event.get('error_here')]
                [result] = [event for event in records if 'exit_status' in event]
                assert status == 1 and origin['kind'] == owner and origin['errors'] == result['diagnostics'] == report, origin
                if owner == 'Build':
                    assert origin['outcome'] == 'reused', origin

            editor.open(unit, source)
            uri = (scope / site).as_uri()
            version = 1 if site == name else None
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                    and m['params']['uri'] == uri and m['params'].get('version') == version,
                                    f'the missing {header} header')
            [error] = published['params']['diagnostics']
            assert error['code'] == code and f'{cause}: {header}' in error['message'], error
            assert error['range'] == {'start': {'line': line - 1, 'character': column},
                                      'end': {'line': line - 1, 'character': column + len(written)}}, error
            assert f'help: {help_text}' in error['message'], error

            # The details pane occupies less than half the terminal. Leave room for TMPDIR in absolute paths.
            columns = max(360, 3 * max(len(row.encode()) for row in report.splitlines()))
            for trace_flags, owner in ((flags, 'Pp'), (preprocess_flags, 'Preprocess')):
                trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(40, columns),
                            command=['cxx', '--trace-engine=interactive', *trace_flags])
                try:
                    assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
                    trace.send(b'x')

                    def shows_header(out):
                        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
                        visible = [row.strip() for row in plain_lines(pane)]
                        caret = f'    | {" " * column}{underline}'
                        return (owner in visible and f'{line} | {line_text}' in visible
                                and any(f'\x1b[1;31m{headline}\x1b[0m' in row for row in pane)
                                and any(f'\x1b[1;31m{caret}\x1b[0m' in row for row in pane)
                                and any(f'\x1b[1;32mhelp: {help_text}\x1b[0m' in row for row in pane))

                    assert trace.read_until(shows_header, timeout=15), plain_lines(trace.last_frame())
                finally:
                    trace.send(b'q')
                    status, cooked = trace.wait()
                    os.close(trace.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        (scope / 'generated.hpp').rmdir()
        for header in ('generated.hpp', 'absolute.hpp', 'fallback/vendor.hpp', 'fallback/chain.hpp'):
            (scope / header).write_text('#pragma once\n')
        includer = scope / 'next.cpp'
        editor.change(includer, includer.read_text() + '\n', 2)
        assert editor.diagnostics(wrapper / 'chain.hpp', None, 'the next copy clears the wrapper error') == []
        for name, source, site, *_ in cases:
            for execution in (env.cold, env.daemon):
                assert env.cxx([*include_paths, '-fsyntax-only', name], scope, execution) == (0, b'', b'')
            if site == name:
                unit = scope / name
                editor.change(unit, source + '\n', 2)
                assert editor.diagnostics(unit, 2, 'supplying the header clears the error') == []
    finally:
        assert editor.finish() == 0


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        compile_cases(env)
        argument_count_variants(env)
        nested_recovery(env)
        preprocessor_only(env)
        preprocessor_trace(env)
        editor_case(env)
        missing_headers(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
