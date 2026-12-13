"""Check ordinary function declarations from source header units (#2898)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


def header(type_, marker):
    return f'''\
#ifdef IMPORTER_ONLY
namespace probe {{ short read(short); }}
#else
namespace probe {{ {type_} read({type_}); }}
#endif
#define FROM_HEADER {marker}
'''


def consumer(type_):
    return f'''\
#define IMPORTER_ONLY 1
import "api.hpp";
import "./api.hpp";
static_assert(sizeof(probe::read(0)) == sizeof({type_}));
int main() {{ return probe::read(FROM_HEADER); }}
'''


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {name: value for name, value in resident.items() if name != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    replace_source(scope, 'api.hpp', header('int', 37))
    replace_source(scope, 'definition.cpp', 'namespace probe { int read(int n) { return n + 5; } }\n')
    replace_source(scope, 'main.cpp', consumer('int'))

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if diagnostic is None:
            assert result.returncode == 0, (mode, args, result.stderr)
        else:
            assert result.returncode == 1 and diagnostic in result.stderr, (mode, args, result.stderr)
        return result

    def check_runtime(value):
        for env in (resident, cold):
            run(env, 'main.cpp', 'definition.cpp', '-o', 'program')
            result = subprocess.run([scope / 'program'], cwd=scope, timeout=15)
            assert result.returncode == value, (mode, result.returncode, value)

    try:
        check_runtime(42)
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        replace_source(scope, 'named.cppm', 'export module named;\nexport int offset() { return 7; }\n')
        replace_source(scope, 'main.cpp', 'import named;\nint earlier() { return offset(); }\n'
                       'import "api.hpp";\nint main() { return earlier() + probe::read(FROM_HEADER); }\n')
        for env in (resident, cold):
            run(env, 'main.cpp', 'definition.cpp', 'named.cppm', '-o', 'mixed_imports')
            result = subprocess.run([scope / 'mixed_imports'], cwd=scope, timeout=15)
            assert result.returncode == 49, (mode, result.returncode)

        replace_source(scope, 'api.hpp', 'namespace probe { namespace v1 { int ordinary(); } }\n')
        named_inline = ('export module named;\n'
                        'namespace probe { inline namespace v1 { export int value() { return 42; } } }\n')
        named_ordinary = named_inline.replace('inline namespace', 'namespace')
        conflict = "import reaches incompatible inline definitions of namespace 'probe::v1'"
        for imports in ('import named;\nimport "api.hpp";\n', 'import "api.hpp";\nimport named;\n'):
            replace_source(scope, 'main.cpp', imports + 'int main() { return probe::v1::value() != 42; }\n')
            for provider, diagnostic in ((named_inline, conflict), (named_ordinary, None), (named_inline, conflict)):
                replace_source(scope, 'named.cppm', provider)
                for env in (resident, cold):
                    checked = run(env, '-fsyntax-only', 'named.cppm', 'main.cpp', diagnostic=diagnostic)
                    if diagnostic:
                        assert any('main.cpp:2:' in line and diagnostic in line for line in checked.stderr.splitlines()), (
                            checked.stderr)

        replace_source(scope, 'api.hpp', header('int', 37))
        replace_source(scope, 'main.cpp', 'int early() { return probe::read(0); }\nimport "api.hpp";\n')
        for env in (resident, cold):
            run(env, '-fsyntax-only', 'main.cpp', diagnostic="'probe' is not a namespace or class")
        replace_source(scope, 'main.cpp', consumer('int'))
        replace_source(scope, 'api.hpp', header('long', 38))
        for env in (resident, cold):
            run(env, '-fsyntax-only', 'main.cpp', diagnostic='static assertion')
        replace_source(scope, 'definition.cpp', 'namespace probe { long read(long n) { return n + 5; } }\n')
        replace_source(scope, 'main.cpp', consumer('long'))
        check_runtime(43)

        replace_source(scope, 'main.cpp', 'import "invalid.hpp";\n')
        for declaration in ('int value = 7;', 'int defined_in_header() { return 7; }'):
            replace_source(scope, 'invalid.hpp', declaration + '\n')
            for env in (resident, cold):
                run(env, '-fsyntax-only', 'main.cpp', diagnostic='non-inline external definition')
        replace_source(scope, 'invalid.hpp', 'namespace probe { int read(int); '
                       'int read(int) asm("header_read"); }\n')
        for env in (resident, cold):
            run(env, '-fsyntax-only', 'main.cpp', diagnostic='header-unit declarations are not supported')

        replace_source(scope, 'api.hpp', header('int', 37))
        replace_source(scope, 'definition.cpp', 'namespace probe { int read(int n) { return n + 5; } }\n')
        replace_source(scope, 'main.cpp', consumer('int'))
        check_runtime(42)
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-header-functions-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve() / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
