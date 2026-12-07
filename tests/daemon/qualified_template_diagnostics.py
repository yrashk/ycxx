"""A committed template qualifier keeps its own failure without reparsing its tokens."""
import json
import os
import re
import sys
from typing import NamedTuple

from diagnostics import terminal
from lsp import Editor
from process import Env
from trace_tui import Tui, plain_lines


class Rejection(NamedTuple):
    name: str
    declarations: str
    use: str
    primary: str
    replacement: str
    cause: str | None
    code: str | None
    repaired_use: str | None = None

    @property
    def source(self):
        return self.declarations + self.use + '\n'

    @property
    def repaired(self):
        use = self.repaired_use or self.use.replace(self.primary, self.replacement, 1)
        return self.declarations + use + '\n'


BOX = 'template<class T, int Count> struct Box { static constexpr int n = Count; };\n'
NESTED_BOX = ('namespace ns { template<class T, int Count> struct Box {\n'
              '  template<class> struct Layer { static constexpr int n = Count; };\n'
              '}; }\n')
CASES = (
    Rejection('argument-kind', BOX, 'int result = Box<int, char>::n;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
    Rejection('nested-qualifier', NESTED_BOX, 'int result = ns::Box<int, char>::Layer<long>::n;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
    Rejection('template-template-argument', 'template<class T> struct One {};\n'
              'template<class T, class U> struct Two {};\n'
              'template<template<class, class> class Make> struct Uses { static constexpr int n = 1; };\n',
              'int result = Uses<One>::n;', 'One', 'Two', None, 'template.argument_compatibility'),
    Rejection('builtin-qualification',
              'template<class T, T... Values> struct Sequence { static constexpr int n = sizeof...(Values); };\n',
              'int result = __make_integer_seq<Sequence, int, -1>::n;', '__make_integer_seq', '',
              "the template arguments do not match the parameters of '__make_integer_seq'", None,
              'int result = __make_integer_seq<Sequence, int, 1>::n;'),
    Rejection('shared-closing-token', 'template<int N> struct Value { static constexpr int member = N; };\n'
              'template<class T, int Count> struct Box { template<class> static constexpr int n = Count; };\n',
              'int result = Value<Box<int, char>::template n<int>>::member;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
    Rejection('explicit-nested-tail', 'struct Carrier { template<class> struct Member {}; };\n'
              'template<class T, int Count> struct Box {\n'
              '  template<class> struct Layer { static constexpr int n = Count; };\n'
              '};\n',
              'int result = Box<int, char>::template Layer<Carrier::Member<long>>::n;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
    Rejection('relational-tail', 'template<class T, int Count> struct Box {\n'
              '  template<bool> static constexpr int n = Count;\n};\n',
              'int result = Box<int, char>::template n<1 < 2>;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
    Rejection('named-relational-tail', 'template<class T, int Count> struct Box {\n'
              '  template<bool> static constexpr int n = Count;\n};\n'
              'constexpr int lo = 1, hi = 2;\n',
              'int result = Box<int, char>::template n<lo < hi>;', 'char', '2',
              "argument 2 to template 'Box' must be a constant value", 'template.argument_kind'),
)


def check_selected_trace(env, flags, source_row, marker_row, cause):
    def visible(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        lines = [row.strip() for row in plain_lines(pane)]
        return ('TuFront' in lines and any(cause in row and '\x1b[1;31m' in row for row in pane)
                and any(lines[i:i + 2] == [source_row, marker_row] and '\x1b[1;31m' in pane[i + 1]
                        for i in range(len(lines) - 1)))

    trace = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(33, 400),
                command=['cxx', '--trace-engine=interactive', *flags])
    try:
        assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
        trace.send(b'x')
        assert trace.read_until(visible, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_case(env, editor, case):
    path = env.scope / f'{case.name}.cpp'
    path.write_text(case.source)
    flags = ['-ffreestanding', '-fsyntax-only', path.name]
    line = case.declarations.count('\n')
    column = case.use.index(case.primary)
    marker = '^' + '~' * (len(case.primary) - 1)
    source_row = f'{line + 1} | {case.use}'
    marker_row = '| ' + ' ' * column + marker
    status, out, report = env.cxx(flags, env.scope, env.cold)
    assert status == 1 and not out and report.count(b': error: ') == 1, report
    prefix = f'{path.name}:{line + 1}:{column + 1}: error: '
    assert report.startswith(prefix.encode()), report
    cause = report.decode().splitlines()[0].removeprefix(prefix)
    if case.cause is not None:
        assert cause == case.cause, report
    assert source_row.encode() in report and marker_row.encode() in report, report
    assert env.cxx(flags, env.scope, env.daemon) == (1, b'', report)

    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31m' + marker.encode() in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored
    for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, out, traced = env.cxx(['--trace-engine=json', *flags], env.scope, execution)
        events = [json.loads(row) for row in traced.splitlines()]
        [origin] = [event for event in events if event.get('error_here')]
        [final] = [event for event in events if 'exit_status' in event]
        assert (status, out, origin['kind'], origin['outcome']) == (1, b'', kind, outcome), origin
        assert origin['errors'] == final['diagnostics'] == report.decode(), (origin, final)
    check_selected_trace(env, flags, source_row, marker_row, cause)

    editor.open(path, case.source)
    published = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics' and
                            message['params']['uri'] == path.as_uri() and message['params']['version'] == 1,
                            'a rejected template-id before scope resolution')
    [diagnostic] = published['params']['diagnostics']
    assert cause in diagnostic['message'], diagnostic
    if case.code is not None:
        assert diagnostic['code'] == case.code, diagnostic
    assert diagnostic['range'] == {'start': {'line': line, 'character': column},
                                   'end': {'line': line, 'character': column + len(case.primary)}}, diagnostic
    editor.change(path, case.repaired, 2)
    assert editor.diagnostics(path, 2, 'matching arguments in a template qualifier') == []
    path.write_text(case.repaired)
    assert env.cxx(flags, env.scope, env.cold) == (0, b'', b'')


def enclosing_delimiter(env):
    path = env.scope / 'enclosing-call.cpp'
    source = BOX + 'int f(bool);\nint global;\nint result = f(Box<int, char>::n < missing) > ::global;\n'
    path.write_text(source)
    flags = ['-ffreestanding', '-fsyntax-only', path.name]
    status, _, report = env.cxx(flags, env.scope, env.cold)
    assert status == 1 and report.count(b': error: ') == 2, report
    assert b"argument 2 to template 'Box' must be a constant value" in report, report
    assert any(b'undeclared' in row and b"'missing'" in row for row in report.splitlines()), report
    path.write_text(source.replace('char', '2').replace('missing', '0'))
    assert env.cxx(flags, env.scope, env.cold) == (0, b'', b'')


def valid_controls(env):
    path = env.scope / 'valid.cpp'
    path.write_text('''\
int global;
bool comparison(int left, int right) { return left < ::global && left > right; }
template<class T, int N> struct Value { static constexpr int n = N; };
static_assert(Value<long, 3>::n == 3);
template<class T> concept HasMember = requires { T::n; };
struct Empty {};
static_assert(HasMember<Value<int, 3>> && !HasMember<Empty>);

int Inner;
namespace shadowing {
  template<class> struct Inner {};
  template<class> struct Outer { static constexpr int n = 1; };
  static_assert(Outer<Inner<int>>::n == 1);
}
''')
    result = env.cxx(['-ffreestanding', '-fsyntax-only', path.name], env.scope, env.cold)
    assert result == (0, b'', b''), result


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    editor = Editor(env, env.scope)
    try:
        for case in CASES:
            check_case(env, editor, case)
        enclosing_delimiter(env)
        valid_controls(env)
    finally:
        try:
            assert editor.finish() == 0
        finally:
            env.close()


if __name__ == '__main__':
    main()
