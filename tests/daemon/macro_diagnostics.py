"""Check macro arity messages and definition ranges in CLI, editor and trace output."""
import json
import os
import sys

from lsp import Editor
from process import Env


DEFINITIONS = '#define ONE(x) x\n#define VAR(x, y, ...) (x + y)\n'
TOO_MANY = 'int x = ONE(1, 345);\n'
INCLUDE = '#include "definitions.hpp"\n'
MESSAGE = "macro 'ONE' expects 1 argument, but received 2"


def compile_cases(env):
    definition = env.scope / 'definitions.hpp'
    (env.scope / 'invocation.hpp').write_text(TOO_MANY)
    (env.scope / 'macro.cpp').write_text(INCLUDE + '#include "invocation.hpp"\nint y = unresolved;\n')
    flags = ['-ffreestanding', '-fsyntax-only', 'macro.cpp']
    for blank_lines in (0, 2):
        definition.write_text('\n' * blank_lines + DEFINITIONS)
        cold = env.cxx(flags, env.scope, env.cold)
        warm = env.cxx(flags, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        report = cold[2].decode()
        assert f'invocation.hpp:1:16: error: {MESSAGE}' in report and '^~~' in report, report
        assert f'definitions.hpp:{blank_lines + 1}:9: note: macro defined here' in report, report
        assert '[cpp.replace.general]' in report, report
        assert report.count(': error:') == 2 and "use of undeclared identifier 'unresolved'" in report, report

    trace = env.cxx(['--trace-engine=json', *flags], env.scope, env.cold)
    events = [json.loads(line) for line in trace[2].splitlines()]
    assert any(e.get('kind') == 'TuFront' and 'macro defined here' in e.get('errors', '') for e in events), events
    pp = env.cxx(['-ffreestanding', '-E', 'macro.cpp'], env.scope, env.cold)
    assert pp[0] == 1 and MESSAGE.encode() in pp[2], pp

    (env.scope / 'macro.cpp').write_text(INCLUDE + 'int y = VAR(1);\n')
    failed = env.cxx(flags, env.scope, env.daemon)
    assert failed[0] == 1 and b"macro 'VAR' expects at least 2 arguments, but received 1" in failed[2], failed
    (env.scope / 'macro.cpp').write_text(INCLUDE + 'static_assert(VAR(1, 2) == ONE(3));\n')
    assert env.cxx(flags, env.scope, env.daemon) == (0, b'', b'')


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


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        compile_cases(env)
        editor_case(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()
