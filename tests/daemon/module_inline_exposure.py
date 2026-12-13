"""Check inline function exposure in module purview and GCC's emission-time policy."""

from pathlib import Path
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


PRIMARY = 'export module lib;\n'
HIDDEN = 'static int hidden() noexcept { return 7; }\n'
EXPOSED = 'inline int exposed() { return hidden(); }\n'
OVERLOADS = 'static int hidden(int) { return 7; } int hidden(long) { return 9; }\n'
ASSOCIATED = ('module;\n#include "associated.h"\n' + PRIMARY + 'namespace API {\n'
              'static int hidden(Box, int) { return 7; } int hidden(Box, long) { return 9; }\n}\n')
DIAGNOSTIC = "inline function 'exposed' exposes TU-local function 'hidden'"

# The final two fields select the pinned spec and peer exposure verdicts.
CASES = (
    (PRIMARY + HIDDEN + 'export ' + EXPOSED, True, True),
    ('export module lib:part;\n' + HIDDEN + EXPOSED, True, True),
    ('module lib:part;\n' + HIDDEN + EXPOSED, True, True),
    (PRIMARY + HIDDEN + 'export inline int exposed();\n' + EXPOSED.removeprefix('inline '), True, True),
    (PRIMARY + 'namespace N { ' + HIDDEN + '}\n'
     'export inline int exposed() { return N::hidden(); }\n', True, True),
    (PRIMARY + 'namespace { int hidden() { return 7; } }\n' + EXPOSED, True, True),
    (PRIMARY + OVERLOADS + 'inline int exposed() { return hidden(0); }\n', True, True),
    (PRIMARY + OVERLOADS + 'inline int exposed() { return hidden(0L); }\n', True, False),
    (PRIMARY + OVERLOADS + 'inline int (*exposed())(int) { return &hidden; }\n', True, True),
    (PRIMARY + OVERLOADS + 'inline int (*exposed())(long) { return &hidden; }\n', True, False),
    (ASSOCIATED + 'inline int exposed() { return hidden(API::Box{}, 0L); }\n', True, False),
    (ASSOCIATED + 'inline int exposed() { return hidden(API::Box{}, 0); }\n', True, True),
    (PRIMARY + HIDDEN + 'export inline int exposed() { '
     'auto call = [](auto value) { return hidden() + value; }; return call(2); }\n', True, True),
    (PRIMARY + HIDDEN + EXPOSED.removeprefix('inline '), False, False),
    (PRIMARY + HIDDEN + 'static ' + EXPOSED, False, False),
    (PRIMARY + HIDDEN + 'inline int exposed(int hidden) { return hidden; }\n', False, False),
)


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    (scope / 'provider.cppm').write_text(PRIMARY + HIDDEN + EXPOSED, encoding='utf-8')
    (scope / 'associated.h').write_text('namespace API { struct Box { }; }\n', encoding='utf-8')

    def run(env, action, severity=None, *flags):
        output = scope / ('provider.ycmi' if action == 'interface' else 'provider.o')
        output.unlink(missing_ok=True)
        args = {'syntax': ('-fsyntax-only',), 'object': ('-c', '-o', str(output)),
                'interface': ('--precompile', '-o', str(output))}
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}',
                            *flags, *args[action], 'provider.cppm')
        assert result.returncode == (severity == 'error'), (mode, action, result.stderr)
        if severity:
            assert result.stderr.count(f'{severity}: {DIAGNOSTIC}') == 1, (mode, action, result.stderr)
        else:
            assert not result.stderr, (mode, action, result.stderr)
        assert output.is_file() == (action != 'syntax' and severity != 'error'), (mode, action, result.stderr)
        interface = output.read_bytes() if action == 'interface' and output.is_file() else None
        return result.returncode, result.stderr, interface

    def expected(action, spec, peer, gcc_evaluated=True):
        if mode == 'spec':
            return 'error' if spec else None
        if mode == 'gcc':
            return 'error' if peer and gcc_evaluated and action != 'syntax' else None
        return 'warning' if peer else None

    def compare(action, severity):
        assert run(resident, action, severity) == run(cold, action, severity)

    try:
        # Interleave actions sharing the same resident semantic analysis.
        for action in ('syntax', 'object', 'syntax', 'object'):
            compare(action, expected(action, True, True))
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        compare('interface', expected('interface', True, True))
        if mode == 'clang':
            run(resident, 'syntax', None, '-Wno-TU-local-entity-exposure')
            run(resident, 'syntax', 'error', '-Werror=TU-local-entity-exposure')

        replace_source(scope, 'provider.cppm', PRIMARY + HIDDEN.removeprefix('static ') + EXPOSED)
        compare('object', None)
        compare('interface', None)
        replace_source(scope, 'provider.cppm', PRIMARY + HIDDEN + EXPOSED)
        compare('object', expected('object', True, True))
        compare('interface', expected('interface', True, True))

        for source, spec, peer in CASES:
            replace_source(scope, 'provider.cppm', source)
            run(cold, 'object', expected('object', spec, peer))
        for body in ('inline bool exposed() { return noexcept(hidden()); }\n',
                     'inline int exposed() { if constexpr (false) return hidden(); return 1; }\n'):
            replace_source(scope, 'provider.cppm', PRIMARY + HIDDEN + body)
            compare('object', expected('object', True, True, gcc_evaluated=False))
        for requirement in ('requires { hidden(); }', 'requires (decltype(hidden()) n) { n; }'):
            replace_source(scope, 'provider.cppm', PRIMARY + HIDDEN +
                           f'inline int exposed() {{ static_assert({requirement}); return 1; }}\n')
            compare('object', expected('object', True, True, gcc_evaluated=False))
            if mode == 'clang':
                run(resident, 'object', None, '-Wno-TU-local-entity-exposure')
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-exposure-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve() / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
