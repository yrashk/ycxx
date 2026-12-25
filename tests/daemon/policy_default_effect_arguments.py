"""Check policy evidence for implicit arguments and contracts in separate input units."""

from pathlib import Path
import json
import os
import re
import sys

from diagnostics import POLICIES_INCLUDE, terminal
from lsp import Editor
from process import Env
from trace_tui import Tui, plain_lines


EFFECTS = '''\
#pragma once
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
namespace file { struct Read; }
using Read = fx::set<file::Read>;
using Empty = fx::set<>;
'''
DEFAULT = '''\
#include "effects.hpp"
@CONTRACT@int read(int, int) noexcept;
[[=fx::trusted_contract<Empty>{}]] int callee(int = read(1, 2)) noexcept;
[[=fx::contract<Empty>{}]] int check() noexcept {
  return callee();
}
'''
DECLARED = '[[=fx::trusted_contract<Read>{}]] '
GUIDE = 'https://ycxx.org/guides/editors/#check-ycxx-policies'
IMPLICIT = "this call evaluates a default argument that calls 'read'"
FORBIDDEN = "'read' may use effect 'file::Read', which the caller's contract does not allow"
UNVERIFIED = "cannot verify the effects of 'read' because it has no effect contract"
CALLER_ALLOWED = 'this contract lists the effects the caller permits'
CALLER_KNOWN = "this contract requires each call's effects to be known"
CALLEE = "the called function's contract permits 'file::Read'"
ALLOW_HELP = "use a call within the declared effects, or allow the effect named by the callee's contract"
KNOWN_HELP = 'declare the called function\'s effects, or call a function with a known effect contract'
OPTIONS = ['-ffreestanding', '-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-fsyntax-only']


def check_rendering(env, args, filename, line, call, cause, notes, help_text):
    status, stdout, stderr = env.cxx(args, env.scope, env.cold)
    report = stderr.decode()
    headline = f'{filename}:{line}:10: error: {cause}'
    excerpt = f'{line} |   return {call};'
    caret = '^' + '~' * (len(call) - 1)
    help_line = 'help: ' + help_text
    assert status == 1 and not stdout and report.count('error:') == 1, report
    assert f'{headline}\n  {excerpt}\n    | {" " * 9}{caret}\n' in report, report
    assert all(note in report for note in notes) and help_line in report and 'see: ' + GUIDE in report, report

    for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
        status, out, encoded = env.cxx(['--trace-engine=json', *args], env.scope, execution)
        records = [json.loads(row) for row in encoded.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        [result] = [record for record in records if 'exit_status' in record]
        assert status == result['exit_status'] == 1 and not out and result['diagnostics'] == report, result
        assert (origin['kind'], origin['outcome'], origin['errors']) == ('Build', outcome, report), origin

    status, ansi = terminal(env, args)
    assert status == 1 and re.sub(rb'\x1b\[[0-9;]*m', b'', ansi) == stderr, ansi
    assert b'\x1b[1;31m' + caret.encode() in ansi and b'\x1b[1;32mhelp' in ansi, ansi
    assert ansi.count(b'\x1b[1;36mnote') == len(notes), ansi

    trace = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(53, 440),
                command=['cxx', '--trace-engine=interactive', *args])

    def shows_cause(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        text = [row.strip() for row in plain_lines(pane)]
        return ('Build' in text
                and any(headline in row and '\x1b[1;31m' in row for row in pane)
                and any(text[i:i + 2] == [excerpt, '| ' + ' ' * 9 + caret] and '\x1b[1;31m' in pane[i + 1]
                        for i in range(len(pane) - 1))
                and all(any(note in row and '\x1b[1;36m' in row for row in pane) for note in notes)
                and any(help_line in row and '\x1b[1;32m' in row for row in pane))

    try:
        assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
        trace.send(b'x')
        assert trace.read_until(shows_cause, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_default(env, editor, filename, contract, cause, help_text, obligation):
    source = DEFAULT.replace('@CONTRACT@', contract)
    unit = env.scope / filename
    unit.write_text(source)
    notes = [f'{filename}:5:10: note: {IMPLICIT}', f'{filename}:4:3: note: {obligation}']
    if contract:
        notes.append(f'{filename}:2:3: note: {CALLEE}')
    args = [*OPTIONS, filename]
    check_rendering(env, args, filename, 5, 'callee()', cause, notes, help_text)

    editor.open(unit, source)
    published = editor.wait(lambda msg: msg.get('method') == 'textDocument/publishDiagnostics' and
                            msg['params']['uri'] == unit.as_uri() and msg['params'].get('version') == 1,
                            'effect evidence for an omitted argument')
    [diagnostic] = published['params']['diagnostics']
    assert diagnostic['code'] == 'policy.effect_call' and diagnostic['severity'] == 1, diagnostic
    assert diagnostic['codeDescription']['href'] == GUIDE, diagnostic
    assert diagnostic['range'] == {'start': {'line': 4, 'character': 9},
                                   'end': {'line': 4, 'character': 17}}, diagnostic
    assert cause in diagnostic['message'] and help_text in diagnostic['message'], diagnostic
    related = {item['message']: item['location'] for item in diagnostic['relatedInformation']}
    expected = {IMPLICIT: (4, 9), obligation: (3, 2)}
    if contract:
        expected[CALLEE] = (1, 2)
    assert related.keys() == expected.keys() and len(diagnostic['relatedInformation']) == len(expected), related
    for note, (line, column) in expected.items():
        assert related[note]['uri'] == unit.as_uri(), related
        span = diagnostic['range'] if note == IMPLICIT else {'start': {'line': line, 'character': column},
                                                             'end': {'line': line, 'character': column + 1}}
        assert related[note]['range'] == span, related

    explicit = source.replace('return callee();', 'return callee(0);')
    editor.change(unit, explicit, 2)
    assert editor.diagnostics(unit, 2, 'an explicit argument bypasses the unverified default') == []
    unit.write_text(explicit)
    assert env.cxx(args, env.scope, env.cold) == env.cxx(args, env.scope, env.daemon) == (0, b'', b'')


def check_separate_units(env):
    caller_contract = '#include "effects.hpp"\n[[=fx::contract<Empty>{}]] int run(int) noexcept;\n'
    provider_contract = '#include "effects.hpp"\n[[=fx::trusted_contract<Read>{}]] int step(int) noexcept;\n'
    (env.scope / 'caller-contract.cpp').write_text(caller_contract)
    (env.scope / 'caller.cpp').write_text('int step(int) noexcept;\nint run(int n) noexcept {\n  return step(n);\n}\n')
    provider = env.scope / 'provider-contract.cpp'
    args = [*OPTIONS, 'caller-contract.cpp', provider.name, 'caller.cpp']
    cause = "'step' may use effect 'file::Read', which the caller's contract does not allow"
    for padding in (0, 2):
        provider.write_text('\n' * padding + provider_contract)
        notes = [f'caller-contract.cpp:2:3: note: {CALLER_ALLOWED}', f'{provider.name}:{2 + padding}:3: note: {CALLEE}']
        check_rendering(env, args, 'caller.cpp', 3, 'step(n)', cause, notes, ALLOW_HELP)
    (env.scope / 'caller-contract.cpp').write_text(caller_contract.replace('contract<Empty>', 'contract<Read>'))
    assert env.cxx(args, env.scope, env.cold) == env.cxx(args, env.scope, env.daemon) == (0, b'', b'')


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    env.scope = env.scope.resolve()
    (env.scope / 'effects.hpp').write_text(EFFECTS)
    (env.scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(env.scope), 'file': name, 'arguments': ['c++', *OPTIONS, name]}
        for name in ('default-arg.cpp', 'unchecked-default.cpp')
    ]))
    try:
        editor = Editor(env, env.scope)
        try:
            check_default(env, editor, 'default-arg.cpp', DECLARED, FORBIDDEN, ALLOW_HELP, CALLER_ALLOWED)
            check_default(env, editor, 'unchecked-default.cpp', '', UNVERIFIED, KNOWN_HELP, CALLER_KNOWN)
        finally:
            assert editor.finish() == 0
        check_separate_units(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
