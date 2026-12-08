"""Show the predicate or operation that caused constant evaluation to fail."""
import json
import os
import re
import sys

from diagnostics import terminal
from lsp import Editor
from process import Env
from trace_tui import Tui, plain_lines


HEADER = 'consteval int quotient(int x) { return 32 / x; }\n'
SOURCE = '#include "quotient.hpp"\nint value = quotient(0);\n'
FLAGS = ['-ffreestanding', '-fsyntax-only', 'constant.cpp']


def assertion_reports(env):
    scope = env.scope.resolve()
    plain = scope / 'plain-assert.cpp'
    header = scope / 'gate.hpp'
    unit = scope / 'use-gate.cpp'
    plain_text = 'static_assert(1 + 1 == 3);\n'
    condition = 'sizeof(T) > 4'
    message = 'the gate needs a larger value type'
    declarations = f'''\
template<class T> struct Gate {{
  explicit Gate(T value) {{ static_assert({condition}, "{message}"); }}
}};
template<class T> struct ConstructorTemplate {{
  template<class U> explicit ConstructorTemplate(U value) {{
    static_assert(sizeof(U) > 4, "the constructor needs a larger argument type");
  }}
}};
'''
    invocation = 'Gate<int>{1}'
    use = f'#include "gate.hpp"\nGate<int> make() {{ return {invocation}; }}\n'
    plain.write_text(plain_text)
    header.write_text(declarations)
    unit.write_text(use)
    flags = ['-ffreestanding', '-fsyntax-only', unit.name]
    plain_flags = [*flags[:-1], plain.name]
    plain_column = plain_text.index('1 + 1 == 3')
    plain_marker = '    | ' + ' ' * plain_column + '^~~~~~~~~~'
    status, _, plain_report = env.cxx(plain_flags, scope, env.cold)
    assert status == 1 and (status, b'', plain_report) == env.cxx(plain_flags, scope, env.daemon), plain_report
    assert f'{plain.name}:1:{plain_column + 1}: error: static assertion failed'.encode() in plain_report, plain_report
    assert plain_marker.encode() in plain_report and b'[dcl.pre]' in plain_report, plain_report
    status, styled_plain = terminal(env, plain_flags)
    assert status == 1 and b'\x1b[1;31merror' in styled_plain, styled_plain
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled_plain) == plain_report, styled_plain

    column = declarations.splitlines()[1].index(condition)
    use_column = use.splitlines()[1].index(invocation)
    primary = f'gate.hpp:2:{column + 1}: error: static assertion failed: {message}'
    primary_marker = '    | ' + ' ' * column + '^' + '~' * (len(condition) - 1)
    use_marker = '    | ' + ' ' * use_column + '^' + '~' * (len(invocation) - 1)
    status, _, report = env.cxx(flags, scope, env.cold)
    assert status == 1 and (status, b'', report) == env.cxx(flags, scope, env.daemon), report
    assert all(text.encode() in report for text in (primary, primary_marker, use_marker, '[dcl.pre]')), report
    assert f"{unit.name}:2:{use_column + 1}: note: instantiation of 'Gate<int>".encode() in report, report
    status, styled = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in styled and b'\x1b[1;36mnote' in styled, styled
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

    for arguments, expected in ((plain_flags, plain_report), (flags, report)):
        for execution, owner in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
            status, _, stderr = env.cxx(['--trace-engine=json', *arguments], scope, execution)
            records = [json.loads(row) for row in stderr.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == 1 and origin['kind'] == owner and origin['errors'] == result['diagnostics'] == expected.decode(), records
            if owner == 'Build':
                assert origin['outcome'] == 'reused', origin

    editor = Editor(env, scope)
    try:
        editor.open(plain, plain_text)
        published = editor.wait(lambda packet: packet.get('method') == 'textDocument/publishDiagnostics'
                                and packet['params']['uri'] == plain.as_uri(), 'the failed standalone assertion')
        [plain_error] = published['params']['diagnostics']
        assert plain_error['code'] == 'constant.static_assert_failed' and plain_error['codeDescription']['href'].endswith('/dcl.pre'), plain_error
        assert plain_error['range'] == {'start': {'line': 0, 'character': plain_column},
                                        'end': {'line': 0, 'character': plain_column + len('1 + 1 == 3')}}, plain_error
        assert not plain_error.get('relatedInformation'), plain_error
        editor.open(header, declarations)
        editor.open(unit, use)
        published = editor.wait(lambda packet: packet.get('method') == 'textDocument/publishDiagnostics'
                                and packet['params']['uri'] == header.as_uri()
                                and any(message in item['message'] for item in packet['params']['diagnostics']),
                                'the failed constructor assertion and its invoking expression')
        assert published is not None
        [error] = published['params']['diagnostics']
        assert error['code'] == 'constant.static_assert_failed' and error['codeDescription']['href'].endswith('/dcl.pre'), error
        assert error['range'] == {'start': {'line': 1, 'character': column},
                                  'end': {'line': 1, 'character': column + len(condition)}}, error
        [note] = error['relatedInformation']
        assert note['location'] == {'uri': unit.as_uri(), 'range': {'start': {'line': 1, 'character': use_column},
                                     'end': {'line': 1, 'character': use_column + len(invocation)}}}, note
        assert note['message'].startswith("instantiation of 'Gate<int>"), note
    finally:
        assert editor.finish() == 0

    def check_trace(arguments, predicate):
        # Leave room for both source excerpts after the query's trace metadata.
        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(42, 380),
                    command=['cxx', '--trace-engine=interactive', *arguments])
        try:
            assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
            trace.send(b'x')
            assert trace.read_until(predicate, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    def shows_assertion(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        for symbol, marker in (('\x1b[1;31m', primary_marker), ('\x1b[1;36m', use_marker)):
            if not any(marker.strip() in row for row in plain_lines([row for row in pane if symbol in row])):
                return False
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any(message in row for row in pane) and any("instantiation of 'Gate<int>" in row for row in pane))

    def shows_plain_assertion(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        red = plain_lines([row for row in pane if '\x1b[1;31m' in row])
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any('static assertion failed' in row for row in red) and any(plain_marker.strip() in row for row in red))

    check_trace(plain_flags, shows_plain_assertion)
    check_trace(flags, shows_assertion)

    for expression in (f'Gate<int>{{{invocation}}}', f'Gate<int>{{Gate<int>{{{invocation}}}}}',
                       f'Gate<int>{{({invocation})}}'):
        elided = use.replace(invocation, expression)
        unit.write_text(elided)
        inner_column = elided.splitlines()[1].rindex(invocation)
        status, _, report = env.cxx(flags, scope, env.daemon)
        marker = '    | ' + ' ' * inner_column + '^' + '~' * (len(invocation) - 1)
        assert status == 1 and f'{unit.name}:2:{inner_column + 1}: note:'.encode() in report and marker.encode() in report, report

    deduced = 'Gate{1}'
    unit.write_text(use.replace(invocation, deduced))
    status, _, report = env.cxx(flags, scope, env.daemon)
    marker = '    | ' + ' ' * use_column + '^' + '~' * (len(deduced) - 1)
    assert status == 1 and f'{unit.name}:2:{use_column + 1}: note:'.encode() in report and marker.encode() in report, report

    specialized = 'ConstructorTemplate<int>{1}'
    constructor_template = f'#include "gate.hpp"\nConstructorTemplate<int> make() {{ return {specialized}; }}\n'
    unit.write_text(constructor_template)
    call_column = constructor_template.splitlines()[1].index(specialized)
    status, _, report = env.cxx(flags, scope, env.daemon)
    marker = '    | ' + ' ' * call_column + '^' + '~' * (len(specialized) - 1)
    assert status == 1 and b'the constructor needs a larger argument type' in report, report
    assert f'{unit.name}:2:{call_column + 1}: note:'.encode() in report and marker.encode() in report, report

    unit.write_text('#include "gate.hpp"\nusing DeclaredOnly = decltype(Gate<int>{1});\n')
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')
    unit.write_text(use.replace('Gate<int>', 'Gate<long long>'))
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        header = env.scope / 'quotient.hpp'
        unit = env.scope / 'constant.cpp'
        unit.write_text(SOURCE)

        for line in (1, 3):
            header.write_text('\n' * (line - 1) + HEADER)
            cold = env.cxx(FLAGS, env.scope, env.cold)
            warm = env.cxx(FLAGS, env.scope, env.daemon)
            assert cold == warm and cold[0] == 1, (cold, warm)
            report = cold[2].decode()
            assert 'not a constant expression: division by zero' in report, report
            assert 'quotient(0)' in report and '^~~~~~~~~~~' in report, report
            assert f'quotient.hpp:{line}:' in report and 'constant evaluation failed here' in report, report
            assert 'return 32 / x;' in report and '[expr.const]' in report, report

        trace = env.cxx(['--trace-engine=json', *FLAGS], env.scope, env.cold)
        events = [json.loads(line) for line in trace[2].splitlines()]
        assert any(event.get('kind') == 'TuFront' and
                   'constant evaluation failed here' in event.get('errors', '') for event in events), events

        unit.write_text(SOURCE.replace('quotient(0)', 'quotient(2)'))
        assert env.cxx(FLAGS, env.scope, env.daemon) == (0, b'', b'')
        assertion_reports(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
