"""Check candidate evidence for a failed member call through the public frontends."""
import os
import sys

from lsp import Editor
from process import Env


HEADER = """struct Point {};
template<class T> concept Number = requires(T a) { a + a; };
struct Writer {
  template<Number T> void write(T);
  template<class T> void write(T*);
  void write(int);
};
struct Callable {
  void operator()(this Callable&, int);
};
"""
CALL = "writer.write(Point{})"
MEMBER = '#include "writer.hpp"\nvoid test(Writer& writer) { ' + CALL + '; }\n'
OPERATOR = '#include "writer.hpp"\nvoid test(Callable& apply) { apply(Point{}); }\n'
DEDUCTION = "candidate 'write': template arguments could not be deduced from argument 1 of type 'Point'"
FALLBACK = """#include "writer.hpp"
struct Fallback {
  template<Number T> constexpr int write(T) { return 1; }
  constexpr int write(Point) { return 2; }
};
static_assert(Fallback{}.write(Point{}) == 2);
"""


def command_line(env):
    def report(name, source, status=1):
        (env.scope / name).write_text(source)
        args = ['-ffreestanding', '-fsyntax-only', name]
        cold = env.cxx(args, env.scope, env.cold)
        warm = env.cxx(args, env.scope, env.daemon)
        assert cold == warm and cold[0] == status, (cold, warm)
        return cold[2].decode()

    member = report('member.cpp', MEMBER)
    assert member.count(': error:') == 1 and "^" + "~" * (len(CALL) - 1) in member, member
    assert "writer.hpp:4:" in member and "'write' has unsatisfied constraints" in member, member
    assert "writer.hpp:2:" in member and "constraint 'Number<Point>'" in member, member
    assert "operator '+' cannot be used with 'Point' and 'Point'" in member, member
    assert f'writer.hpp:5:26: note: {DEDUCTION}' in member, member
    assert "writer.hpp:6:" in member and "argument 1 of type 'Point' cannot convert to 'int'" in member, member

    overload = report('operator.cpp', OPERATOR)
    assert "no matching function for call to 'operator()'" in overload and "writer.hpp:9:" in overload, overload
    assert "^" + "~" * (len('apply(Point{})') - 1) in overload, overload
    assert "argument 1 of type 'Point' cannot convert to 'int'" in overload, overload

    assert report('fallback.cpp', FALLBACK, status=0) == ''


def editor_snapshot(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope)
    header = scope / 'writer.hpp'
    unit = scope / 'member.cpp'
    editor.open(header, HEADER)
    editor.open(unit, MEMBER)

    def report(version):
        message = editor.wait(
            lambda m: m.get('method') == 'textDocument/publishDiagnostics'
            and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
            'member call with declaration and requirement ranges')
        [diagnostic] = message['params']['diagnostics']
        return diagnostic

    diagnostic = report(1)
    start = MEMBER.splitlines()[1].index(CALL)
    assert diagnostic['range'] == {
        'start': {'line': 1, 'character': start},
        'end': {'line': 1, 'character': start + len(CALL)},
    }, diagnostic
    related = diagnostic['relatedInformation']
    assert all(note['location']['uri'] == header.as_uri() for note in related), related
    by_line = {note['location']['range']['start']['line']: note['message'] for note in related}
    assert {1, 3, 4, 5} == set(by_line), by_line
    assert 'unsatisfied constraints' in by_line[3] and by_line[4] == DEDUCTION, by_line
    assert "cannot convert to 'int'" in by_line[5] and "operator '+'" in by_line[1], by_line

    editor.change(header, '\n' + HEADER, 2)
    editor.change(unit, MEMBER + '\n', 2)
    moved = report(2)
    assert moved['range'] == diagnostic['range'], moved
    moved_lines = {note['location']['range']['start']['line'] for note in moved['relatedInformation']}
    assert moved_lines == {line + 1 for line in by_line}, moved

    header = scope / 'grouped-member.hpp'
    unit = scope / 'grouped-member.cpp'
    declaration = 'struct Writer { void write(int), write(int*); };\n'
    source = '#include "grouped-member.hpp"\nstruct Arg {};\nvoid test(Writer& w) { w.write(Arg{}); }\n'
    editor.open(header, declaration)
    editor.open(unit, source)

    def grouped(line, version):
        notes = report(version)['relatedInformation']
        assert len(notes) == 2 and all(note['location']['uri'] == header.as_uri() for note in notes), notes
        by_type = {note['message'].rsplit("'", 2)[1]: note['location']['range']['start'] for note in notes}
        assert by_type == {
            'int': {'line': line, 'character': declaration.index('write')},
            'int *': {'line': line, 'character': declaration.rindex('write')},
        }, notes

    grouped(0, 1)
    editor.change(header, '\n' + declaration, 2)
    editor.change(unit, source + '\n', 2)
    grouped(1, 2)
    assert editor.finish() == 0


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        (env.scope / 'writer.hpp').write_text(HEADER)
        command_line(env)
        editor_snapshot(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
