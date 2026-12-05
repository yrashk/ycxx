"""Exercise rich diagnostic output through cold, resident, terminal and editor entry points."""
import json
import os
import pty
import select
import subprocess
import sys
import time
from pathlib import Path

from lsp import Editor
from process import Env


HEADER = """template<class T> concept Number = requires(T a) { a + a; };
auto twice(Number auto x) { return x + x; }
"""
CALL = '#include "number.hpp"\nstruct Point {};\nint f() { /* 🌱 */ return twice(Point{}); }\n'
FALLBACK = """template<class T>
    requires requires(T value) { value.ready(); }
constexpr int choose(T) { return 1; }
constexpr int choose(long) { return 2; }
static_assert(choose(0) == 2);
"""
AMBIGUOUS = 'void choose(int, long);\nvoid choose(long, int);\nvoid f() { choose(0, 0); }\n'
SYNTAX = "auto tag() { return 'az'; }\nstruct Record { int value; }\n"
POLICIES_INCLUDE = Path(__file__).resolve().parents[2] / 'packages' / 'ycxx-policies' / 'include'
POLICY_BUDGET = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Send;
using One = fx::set<fx::at_most<Send, 1>>;
[[=fx::trusted_contract<One>{}]] int send(int) noexcept;
[[=fx::contract<One>{}]] int run(int n) noexcept {
  send(n);
  return send(n);
}
'''


def terminal(env, args, **variables):
    master, slave = pty.openpty()
    try:
        settings = dict(env.daemon, TERM='xterm-256color', NO_COLOR='')
        settings.update(variables)
        with subprocess.Popen([env.ycxx, 'cxx', *args], cwd=env.scope, env=settings, stderr=slave) as child:
            # Darwin can drop queued output when the last slave descriptor closes. Keep this
            # descriptor open and drain the master while the child runs.
            chunks = []
            deadline = time.monotonic() + 30
            while child.poll() is None:
                if time.monotonic() >= deadline:
                    child.kill()
                    raise subprocess.TimeoutExpired(child.args, 30)
                if select.select([master], [], [], 0.1)[0]:
                    chunks.append(os.read(master, 4096))
            while select.select([master], [], [], 0)[0]:
                chunks.append(os.read(master, 4096))
            return child.returncode, b''.join(chunks).replace(b'\r\n', b'\n')
    finally:
        os.close(slave)
        os.close(master)


def command_line(env):
    def compile_file(path, *flags, status=1):
        args = ['-ffreestanding', '-fsyntax-only', *flags, path]
        cold = env.cxx(args, env.scope, env.cold)
        warm = env.cxx(args, env.scope, env.daemon)
        assert cold == warm and cold[0] == status, (args, cold, warm)
        return cold[2]

    report = compile_file('call.cpp')
    assert b"no matching function for call to 'twice'" in report, report
    assert report.count(b': error:') == 1 and b'\x1b' not in report, report
    assert b"number.hpp:1:" in report and b"constraint 'Number<Point>'" in report and b'a + a' in report, report
    assert b"operator '+' cannot be used with 'Point' and 'Point'" in report and b'help: pass a type' in report, report
    plain = compile_file('call.cpp', '-fdiagnostics-plain-output')
    assert plain.splitlines() == report.splitlines()[:1], (plain, report)
    assert compile_file('fallback.cpp', status=0) == b''
    ambiguous = compile_file('ambiguous.cpp')
    assert ambiguous.count(b'note: viable candidate') == 2 and b'better than every other' in ambiguous, ambiguous

    declaration = 'void grouped(int), grouped(int*);'
    (env.scope / 'grouped.cpp').write_text('#include "grouped.hpp"\nstruct Arg {};\nvoid f() { grouped(Arg{}); }\n')
    for line in (1, 3):
        (env.scope / 'grouped.hpp').write_text('\n' * (line - 1) + declaration + '\n')
        grouped = compile_file('grouped.cpp')
        for position, target in ((declaration.index('grouped'), 'int'), (declaration.rindex('grouped'), 'int *')):
            note = (f"grouped.hpp:{line}:{position + 1}: note: candidate 'grouped': "
                    f"argument 1 of type 'Arg' cannot convert to '{target}'")
            assert note.encode() in grouped, grouped
            assert b'    | ' + b' ' * position + b'^~~~~~~' in grouped, grouped

    syntax = compile_file('syntax.cpp')
    assert b"insert ';' at syntax.cpp:2:29" in syntax and b"[dcl.pre]" in syntax, syntax
    assert b"'az'" in syntax and b'[lex.ccon]' in syntax, syntax
    assert b'multicharacter' not in compile_file('syntax.cpp', '-Wno-multichar')
    assert b': error: multicharacter' in compile_file('syntax.cpp', '-Werror')
    (env.scope / 'fixed.cpp').write_text(SYNTAX[:-1] + ';\n')
    assert compile_file('fixed.cpp', '-Wno-multichar', status=0) == b''

    flags = ('-ffreestanding', '-fsyntax-only', 'syntax.cpp')
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;33mwarning' in colored and b'\x1b[1;31m^' in colored, colored
    assert b'\x1b[1;32mhelp' in colored, colored
    status, text = terminal(env, [*flags, '-fdiagnostics-color=never'])
    assert status == 1 and text == syntax, text
    status, text = terminal(env, flags, NO_COLOR='1')
    assert status == 1 and text == syntax, text

    flags = ('-ffreestanding', '-fsyntax-only', 'absent.cpp')
    status, colored = terminal(env, flags)
    assert status == 1 and colored == b"ycxx: \x1b[1;31merror\x1b[0m: cannot read 'absent.cpp'\n", colored

    (env.scope / 'number.hpp').write_text('\n' + HEADER)
    moved = compile_file('call.cpp')
    assert b'number.hpp:2:' in moved and moved != report, moved
    (env.scope / 'number.hpp').write_text(HEADER)

    args = ['--trace-engine=json', '-ffreestanding', '-fsyntax-only', 'call.cpp']
    result = env.cxx(args, env.scope, env.cold)
    records = [json.loads(line) for line in result[2].splitlines()]
    details = [r['errors'] for r in records if r.get('kind') == 'TuFront' and 'errors' in r]
    assert details and 'Number<Point>' in details[0] and '^~~~~' in details[0], details
    assert '\x1b' not in details[0], details


def instantiation_paths(env):
    header = env.scope / 'template.hpp'
    header.write_text(
        'template<class T> int step(T value) { return value.count(); }\n'
        'template<class T> int run(T value) { return step(value); }\n')
    source = env.scope / 'instantiate.cpp'
    prefix = '#include "template.hpp"\nstruct Request {};\n'
    first = 'int first() { return run(Request{}); }\n'
    second = 'int second() { return run(Request{}); }\n'

    def report(text):
        source.write_text(text)
        args = ['-ffreestanding', '-fsyntax-only', source.name]
        cold = env.cxx(args, env.scope, env.cold)
        warm = env.cxx(args, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        return cold[2].decode()

    shared = report(prefix + first + second)
    assert shared.count(': error:') == 1 and shared.count('required here') == 2, shared
    assert "no member named 'count'" in shared and 'step<' in shared and 'run<' in shared, shared
    assert '[temp.inst]' in shared, shared
    assert 'template.hpp:2:' in shared and 'instantiate.cpp:3:' in shared and 'return run(Request{})' in shared, shared
    assert 'instantiate.cpp:4:' not in shared, shared
    moved = report(prefix + '\n' + second)
    assert 'instantiate.cpp:4:' in moved and 'instantiate.cpp:3:' not in moved, moved

    distinct = report(
        'template<class T> int fail(T) { static_assert(sizeof(T) == 0, "too big"); return 0; }\n'
        'int a() { return fail(1); }\nint b() { return fail(1L); }\n')
    assert distinct.count(': error:') == 2 and 'fail<int>' in distinct and 'fail<long>' in distinct, distinct

    many = ('template<class T> int leaf(T value) { return value.count(); }\n' +
            ''.join(f'template<class T> int f{i}(T x) {{ return {prior}(x); }}\n'
                    for i, prior in enumerate(['leaf', 'f0', 'f1', 'f2', 'f3', 'f4'])) +
            'struct Request {};\nint root() { return f5(Request{}); }\n')
    deep = report(many)
    assert deep.count('required here') == 5 and '2 intermediate instantiation sites omitted' in deep, deep
    assert 'return f5(Request{})' in deep and 'leaf<' in deep, deep

    member_source = ('struct Mailbox {\n  template<class T> int send(T value) { return value.count(); }\n};\n'
                     'template<class T> int send_all(T value) { return Mailbox{}.send(value); }\n')
    member_call = 'int run() { return send_all(Request{}); }\n'
    written_member = 'Mailbox{}.send(value)'
    member_column = member_source.splitlines()[3].index(written_member)
    member_underline = '    | ' + ' ' * member_column + '^' + '~' * (len(written_member) - 1) + '\n'
    for blank in ('', '\n'):
        header.write_text(blank + member_source)
        member = report(prefix + blank + member_call)
        member_line = 4 + len(blank)
        outer_line = 3 + len(blank)
        assert member.count(': error:') == 1 and member.count('required here') == 2, member
        assert 'Mailbox::send<::Request>' in member and 'send_all<::Request>' in member, member
        assert f'template.hpp:{member_line}:{member_column + 1}: note:' in member and member_underline in member, member
        assert f'instantiate.cpp:{outer_line}:' in member and 'send_all(Request{})' in member, member
        assert '[temp.inst]' in member, member

    traced = env.cxx(['--trace-engine=json', '-ffreestanding', '-fsyntax-only', source.name], env.scope, env.cold)
    events = [json.loads(line) for line in traced[2].splitlines()]
    assert any('Mailbox{}.send(value)' in e.get('errors', '') and 'send_all(Request{})' in e.get('errors', '')
               for e in events if e.get('kind') == 'TuFront'), events

    editor = Editor(env, env.scope.resolve())
    header_uri = header.resolve().as_uri()
    source_uri = source.resolve().as_uri()
    editor.open(header, member_source)
    editor.open(source, prefix + member_call)

    def editor_member(header_line, outer_line):
        def current(message):
            if message.get('method') != 'textDocument/publishDiagnostics' or message['params']['uri'] != header_uri:
                return False
            for diagnostic in message['params']['diagnostics']:
                related = diagnostic.get('relatedInformation', [])
                if related and related[-1]['location']['range']['start']['line'] == outer_line:
                    return True
            return False

        published = editor.wait(current, 'member-template instantiation with both written calls')
        [diagnostic] = published['params']['diagnostics']
        assert "no member named 'count'" in diagnostic['message'], diagnostic
        first, second = diagnostic['relatedInformation']
        for note, uri, line, column, width in (
            (first, header_uri, header_line, member_column, len(written_member)),
            (second, source_uri, outer_line, member_call.index('send_all'), len('send_all(Request{})')),
        ):
            assert note['location'] == {'uri': uri, 'range': {
                'start': {'line': line, 'character': column},
                'end': {'line': line, 'character': column + width},
            }}, diagnostic

    editor_member(3, 2)
    editor.change(header, '\n' + member_source, 2)
    editor.change(source, prefix + '\n' + member_call, 2)
    editor_member(4, 3)
    assert editor.finish() == 0

    address = report('template<class T> int leaf(T value) { return value.count(); }\n'
                     'template<class T> int dispatch(T value) {\n  auto call = &leaf<T>;\n  return call(value);\n}\n'
                     'struct Request {};\nint run() { return dispatch(Request{}); }\n')
    assert address.count('required here') == 1 and 'dispatch<::Request>' in address, address
    assert 'instantiate.cpp:7:' in address and 'dispatch(Request{})' in address and '[temp.inst]' in address, address

    header.write_text('template<class T> int leaf(T value) { return value.count(); }\n'
                      'template<class T> int dispatch(T value) {\n  auto call = &leaf<T>;\n  return call(value);\n}\n'
                      'struct Request {};\nint first() { return dispatch(Request{}); }\n')
    split = report('#include "template.hpp"\nint second() { return leaf(Request{}); }\n')
    assert split.count(': error:') == 1 and split.count('required here') == 1, split
    assert 'instantiate.cpp:2:' in split and 'return leaf(Request{});' in split and 'leaf<::Request>' in split, split
    assert 'dispatch<::Request>' not in split, split

    unevaluated = report('struct Request {};\nint run() {\n'
                         '  auto action = [](auto value) -> int { return value.count(); };\n'
                         '  using Result = decltype(action(Request{}));\n'
                         '  return action(Request{});\n}\n')
    assert unevaluated.count('required here') == 1 and 'instantiate.cpp:5:' in unevaluated, unevaluated
    assert 'instantiate.cpp:4:' not in unevaluated, unevaluated

    nested_unevaluated = report('struct Request {};\n'
                                'template<class T> int run(T value) {\n'
                                '  auto action = [](auto x) -> int { return x.count(); };\n'
                                '  using Result = decltype(action(value));\n'
                                '  return action(value);\n}\n'
                                'int outer() { return run(Request{}); }\n')
    assert nested_unevaluated.count('required here') == 2, nested_unevaluated
    assert 'instantiate.cpp:5:' in nested_unevaluated and 'instantiate.cpp:7:' in nested_unevaluated, nested_unevaluated
    assert 'instantiate.cpp:4:' not in nested_unevaluated, nested_unevaluated


def editor_snapshot(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope)
    unit = scope / 'call.cpp'
    header = scope / 'number.hpp'
    editor.open(header, '\n' + HEADER)
    editor.open(unit, CALL)
    def diagnostic(version):
        uri = unit.as_uri()
        msg = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                          m['params']['uri'] == uri and m['params'].get('version') == version,
                          'structured diagnostics with related header ranges')
        [diagnostic] = msg['params']['diagnostics']
        return diagnostic

    def location(line, column):
        return dict(line=line, character=column)

    d = diagnostic(1)
    call_line = CALL.splitlines()[2]
    start = len(call_line[:call_line.index('twice')].encode('utf-16-le')) // 2
    assert d['range'] == dict(start=location(2, start), end=location(2, start + len('twice(Point{})'))), d
    assert d['code'] == 'overload.no_viable' and d['codeDescription']['href'].endswith('over.match.viable'), d
    related = d['relatedInformation']
    assert len(related) == 3 and all(note['location']['uri'] == header.as_uri() for note in related), d
    assert related[-1]['location']['range']['start'] == location(1, HEADER.index('a + a')), d

    editor.change(header, '\n\n' + HEADER, 2)
    editor.change(unit, CALL + '\n', 2)
    moved = diagnostic(2)
    assert moved['relatedInformation'][-1]['location']['range']['start'] == location(2, HEADER.index('a + a')), moved
    assert editor.finish() == 0


def policy_budget(env):
    scope = env.scope.resolve()
    unit = scope / 'budget.cpp'
    unit.write_text(POLICY_BUDGET)
    flags = ['-fcheck-policies', '-I', str(POLICIES_INCLUDE)]
    status, output = terminal(env, ['-fsyntax-only', *flags, unit.name])
    assert status == 1 and b'\x1b[1;31merror' in output and b'up to 2 times' in output, output
    assert b'\x1b[1;36mnote' in output and b'\x1b[1;32mhelp' in output, output

    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name,
        'arguments': ['c++', *flags, '-c', unit.name, '-o', 'budget.o'],
    }]))
    editor = Editor(env, scope)
    editor.open(unit, POLICY_BUDGET)
    report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                         m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                         'structured diagnostics for the effect budget')
    [diagnostic] = report['params']['diagnostics']
    assert diagnostic['code'] == 'policy.effect_budget', diagnostic
    assert 'at most 1 use' in diagnostic['message'] and 'up to 2 times' in diagnostic['message'], diagnostic
    assert diagnostic['range'] == {'start': {'line': 7, 'character': 9}, 'end': {'line': 7, 'character': 16}}, diagnostic
    assert [note['location']['range']['start']['line'] for note in diagnostic['relatedInformation']] == [5, 6], diagnostic
    editor.change(unit, POLICY_BUDGET.replace('  send(n);\n', ''), 2)
    assert editor.diagnostics(unit, 2, 'effect budget after removing the extra call') == []
    assert editor.finish() == 0


def editor_quick_fix(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope, capabilities={
        'workspace': {'workspaceEdit': {'documentChanges': True}},
        'textDocument': {'codeAction': {'codeActionLiteralSupport': {'codeActionKind': {'valueSet': ['quickfix']}}}},
    })
    assert editor.capabilities.get('codeActionProvider'), editor.capabilities
    unit = scope / 'repair.cpp'

    def diagnostics(version):
        message = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                              m['params']['uri'] == unit.as_uri() and m['params']['version'] == version,
                              'diagnostics for the current edit')
        return message['params']['diagnostics']

    def actions(diagnostic, kind='quickfix'):
        request = editor.request('textDocument/codeAction', {
            'textDocument': {'uri': unit.as_uri()}, 'range': diagnostic['range'],
            'context': {'diagnostics': [diagnostic], 'only': [kind]},
        })
        reply = editor.wait(lambda m: m.get('id') == request, 'quick fixes for the selected diagnostic')
        return reply['result']

    line = 'struct Record { /* 🌱 */ int value; }'
    editor.open(unit, line + '\r\n')
    [original] = diagnostics(1)
    assert actions(original, kind='source.fixAll') == []

    changed = '\r\n' + line + '\r\n'
    editor.change(unit, changed, 2)
    [moved] = diagnostics(2)
    assert actions(original) == []
    [action] = actions(moved)
    assert action['kind'] == 'quickfix' and action['diagnostics'] == [moved], action
    [document] = action['edit']['documentChanges']
    assert document['textDocument'] == {'uri': unit.as_uri(), 'version': 2}, document
    [edit] = document['edits']
    at = {'line': 1, 'character': len(line.encode('utf-16-le')) // 2}
    assert edit == {'range': {'start': at, 'end': at}, 'newText': ';'}, edit
    source = changed.splitlines(keepends=True)
    position = edit['range']['start']
    row = position['line']
    offset = position['character'] * 2
    encoded = source[row].encode('utf-16-le')
    source[row] = (encoded[:offset] + edit['newText'].encode('utf-16-le') + encoded[offset:]).decode('utf-16-le')
    editor.change(unit, ''.join(source), 3)
    assert diagnostics(3) == []
    assert actions(moved) == []

    editor.change(unit, '#define RECORD struct Record { int value; }\nRECORD\n', 4)
    [macro] = diagnostics(4)
    assert actions(macro) == []

    # The real path's unsaved text wins in the shared overlay. Its edit cannot target the
    # alias's differently edited buffer, even though both have the same document version.
    real = scope / 'z-source.cpp'
    real.write_text('int saved;\n')
    unit = scope / 'a-alias.cpp'
    unit.symlink_to(real.name)
    editor.open(real, line + '\n')
    editor.open(unit, 'int unrelated_identifier = 3;\n')
    [conflicting] = diagnostics(1)
    assert actions(conflicting) == []

    editor.change(unit, line + '\n', 2)
    [reconciled] = diagnostics(2)
    [action] = actions(reconciled)
    [document] = action['edit']['documentChanges']
    assert document['textDocument'] == {'uri': unit.as_uri(), 'version': 2}, document

    # A remembered command can compile another spelling of a file for which only the real path
    # is open. The source of that diagnostic is the saved file, though its URI is the buffer's.
    unit = scope / 'remembered.cpp'
    unit.write_text('struct Saved {}\n')
    alias = scope / 'build-name.cpp'
    alias.symlink_to(unit.name)
    status, _, error = env.cxx(['-ffreestanding', '-fsyntax-only', alias.name], scope, env.daemon)
    assert status == 1 and b"expected ';'" in error, error
    editor.open(unit, 'int unrelated_identifier = 3;\n')
    [saved] = diagnostics(1)
    assert actions(saved) == []
    assert editor.finish() == 0


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        for name, source in (('number.hpp', HEADER), ('call.cpp', CALL), ('fallback.cpp', FALLBACK),
                             ('ambiguous.cpp', AMBIGUOUS), ('syntax.cpp', SYNTAX)):
            (env.scope / name).write_text(source)
        if sys.argv[2:] == ['instantiations']:
            instantiation_paths(env)
        else:
            command_line(env)
            editor_snapshot(env)
            instantiation_paths(env)
            editor_quick_fix(env)
            policy_budget(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
