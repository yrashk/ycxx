"""Exercise a configured primary interface across independent and resident builds (#2852)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


CONSUMER = '''\
import test.answer;
import test.answer;
int main() { return value() + answer::offset(); }
'''


def provider(value, parameters=''):
    return f'''\
export module test.answer;
int hidden() {{ return {value}; }}
export int value({parameters}) {{ return hidden(); }}
namespace answer {{ export int offset() {{ return 1; }} }}
'''


def setup(scope, mode):
    scope.mkdir()
    (scope / 'build.ycxx').write_text(''.join(f'''\
cpp.executable "{target}" {{
    sources = ["main.cc", "{target}.cppm"]
    compat = "{mode}"
}}
''' for target in ('first', 'second')), encoding='utf-8')
    (scope / 'main.cc').write_text(CONSUMER, encoding='utf-8')
    (scope / 'first.cppm').write_text(provider(40), encoding='utf-8')
    (scope / 'second.cppm').write_text(provider(41), encoding='utf-8')


def build(ycxx, scope, env, target, value=None, diagnostic=None):
    result = run_client(ycxx, scope, env, 'build', target)
    if diagnostic:
        expected = (diagnostic,) if isinstance(diagnostic, str) else diagnostic
        assert result.returncode == 1 and any(message in result.stderr for message in expected), (target, result.stderr)
        return
    assert result.returncode == 0, (target, result.stderr)
    executable = scope / '.ycxx' / 'out' / target
    completed = subprocess.run([executable], cwd=scope, timeout=15)
    assert completed.returncode == value, (target, completed.returncode, value)


def check(ycxx, root, resident, mode):
    scope, independent = root / mode, root / (mode + '-cold')
    setup(scope, mode)
    setup(independent, mode)
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    try:
        def compare(target, value=None, diagnostic=None):
            build(ycxx, scope, resident, target, value, diagnostic)
            build(ycxx, independent, cold, target, value, diagnostic)

        compare('first', 41)
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        compare('second', 42)
        compare('first', 41)
        for path in (scope, independent):
            replace_source(path, 'first.cppm', provider(42))
        compare('first', 43)
        for path in (scope, independent):
            replace_source(path, 'first.cppm', provider(42, 'int'))
        compare('first', diagnostic=('no matching function', 'too few arguments'))
        compare('second', 42)
        for source, diagnostic in (
            ('import test.answer;\nint main() { return hidden(); }\n', "use of undeclared identifier 'hidden'"),
            ('int main() { return value(); }\nimport test.answer;\n', "use of undeclared identifier 'value'"),
            ('int main() { return answer::offset(); }\nimport test.answer;\n', "'answer' is not a namespace or class"),
            ('import test.answer;\nint value();\nint main() { return value(); }\n', 'different module attachment'),
        ):
            for path in (scope, independent):
                replace_source(path, 'main.cc', source)
            compare('second', diagnostic=diagnostic)
        if mode in ('spec', 'gcc'):
            for path in (scope, independent):
                replace_source(path, 'main.cc', 'int value();\nimport test.answer;\nint main() { return value(); }\n')
            compare('second', diagnostic="call to 'value' is ambiguous")
        for path in (scope, independent):
            replace_source(path, 'main.cc', 'import test.answer;\nint (*selected)() = &value;\n'
                                           'int main() { return selected(); }\n')
        compare('second', 41)

        # A later declaration can add ABI or default-argument information that the
        # builtin-function projection cannot carry yet.
        for declaration in (
            'export int value();\nint value() __asm__("renamed_value");\nint value() { return 41; }\n',
            'export int value(int);\nint value(int n = 41) { return n; }\n',
            'namespace detail { export int value() { return 41; } }\nexport [[deprecated]] using namespace detail;\n',
            'namespace detail { export int value() { return 41; } }\nexport using detail::value;\n',
        ):
            for path in (scope, independent):
                replace_source(path, 'second.cppm', 'export module test.answer;\n' + declaration)
            compare('second', diagnostic="loading named module 'test.answer' is not supported")
        for path in (scope, independent):
            replace_source(path, 'second.cppm', 'export module test.answer;\nnamespace detail {}\n'
                                                'export namespace api = detail;\n')
            replace_source(path, 'main.cc', 'import test.answer;\nusing namespace detail;\nint main() { return 0; }\n')
        compare('second', diagnostic="loading named module 'test.answer' is not supported")

        # The provider's return type can change while its written declaration stays identical.
        for path in (scope, independent):
            replace_source(path, 'main.cc', 'import test.answer;\n'
                           'int check(int n) { return n == 42 ? 42 : 1; }\n'
                           'int check(long n) { return n == 4294967303L ? 43 : 2; }\n'
                           'int main() { auto selected = &value; return check(selected()); }\n')
        for placeholder in ('auto', 'decltype(auto)'):
            for literal, expected in (('42', 42), ('4294967303L', 43), ('42', 42)):
                for path in (scope, independent):
                    replace_source(path, 'second.cppm', 'export module test.answer;\n'
                                   f'export {placeholder} value();\n'
                                   f'{placeholder} value() {{ return {literal}; }}\n')
                compare('second', expected)
        for path, env in ((scope, resident), (independent, cold)):
            artifact = run_client(ycxx, path, env, 'cxx', '-std=c++26', f'-fcompat={mode}',
                                  '--precompile', 'second.cppm', '-o', 'deduced.ycmi')
            assert artifact.returncode == 1 and 'supported exports' in artifact.stderr, (mode, artifact.stderr)
            assert not (path / 'deduced.ycmi').exists()
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def check_implicit(ycxx, root, resident, mode):
    resident_scope, cold_scope = root / f'{mode}-impl', root / f'{mode}-impl-cold'
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    scopes = ((resident_scope, resident), (cold_scope, cold))

    def primary(value, parameters=''):
        return ('export module example;\nexport int answer();\n'
                f'namespace detail {{ int get({parameters}) {{ return {value}; }} }}\n')

    for scope, _ in scopes:
        scope.mkdir()
        (scope / 'build.ycxx').write_text(f'''\
cpp.executable "app" {{
    sources = ["main.cc", "implementation.cc", "primary.cppm"]
    compat = "{mode}"
}}
''', encoding='utf-8')
        (scope / 'main.cc').write_text('import example;\nint main() { return answer(); }\n', encoding='utf-8')
        (scope / 'implementation.cc').write_text(
            'module example;\nint answer() { return detail::get(); }\n', encoding='utf-8',
        )
        (scope / 'primary.cppm').write_text(primary(41), encoding='utf-8')

    def compare(value=None, diagnostic=None):
        for scope, env in scopes:
            build(ycxx, scope, env, 'app', value, diagnostic)

    try:
        compare(41)
        daemon = daemon_identity(ycxx, resident_scope, resident)
        assert daemon is not None
        for value in (42, 41):
            for scope, _ in scopes:
                replace_source(scope, 'primary.cppm', primary(value))
            compare(value)
        for scope, _ in scopes:
            replace_source(scope, 'primary.cppm', primary(42, 'int'))
        compare(diagnostic=('no matching function', 'too few arguments'))
        for scope, _ in scopes:
            replace_source(scope, 'primary.cppm', primary(41))
        compare(41)

        for placeholder, other in (('auto', 'decltype(auto)'), ('decltype(auto)', 'auto')):
            for scope, _ in scopes:
                replace_source(scope, 'primary.cppm', 'export module example;\nexport int answer();\n'
                               f'export {placeholder} read();\n{placeholder} read() {{ return 42; }}\n')
            for spelling in (placeholder, 'int', other, placeholder):
                for scope, _ in scopes:
                    replace_source(scope, 'implementation.cc', 'module example;\n'
                                   f'{spelling} read();\nint answer() {{ return read(); }}\n')
                if spelling == placeholder:
                    compare(42)
                else:
                    compare(diagnostic=('conflicting declaration', 'return type'))

        # A Wasm function-table reference needs the completed signature on the symbol itself.
        wasm_flags = ('--target=wasm32-unknown-unknown', '-ffreestanding', '-std=c++26', f'-fcompat={mode}')
        previous_imports = {}
        for return_type, value in (('int', '42'), ('float', '42.0F')):
            for scope, env in scopes:
                replace_source(scope, 'primary.cppm', 'export module example;\nexport auto read();\n'
                               f'auto read() {{ return {value}; }}\n')
                replace_source(scope, 'implementation.cc', 'module example;\nauto read();\n'
                               f'extern "C" auto lookup() -> {return_type} (*)() {{ return &read; }}\n')
                for name in ('primary.o', 'implementation.o'):
                    (scope / name).unlink(missing_ok=True)
                compiled = run_client(ycxx, scope, env, 'cxx', *wasm_flags, '-c', 'primary.cppm', 'implementation.cc')
                assert compiled.returncode == 0, (mode, return_type, compiled.stderr)
                assert (scope / 'primary.o').is_file()
                imported = (scope / 'implementation.o').read_bytes()
                assert scope not in previous_imports or imported != previous_imports[scope], (mode, return_type)
                previous_imports[scope] = imported
                (scope / 'lookup.wasm').unlink(missing_ok=True)
                linked = run_client(ycxx, scope, env, 'cxx', *wasm_flags, '-nostdlib', '-Wl,--no-entry',
                                    '-Wl,--export=lookup', 'primary.o', 'implementation.o', '-o', 'lookup.wasm')
                assert linked.returncode == 0, (mode, return_type, linked.stderr)
                assert (scope / 'lookup.wasm').read_bytes().startswith(b'\x00asm')
        assert daemon_identity(ycxx, resident_scope, resident) == daemon
    finally:
        run_client(ycxx, resident_scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-import-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve(), env_for(runtime), mode)
            check_implicit(ycxx, Path(temporary).resolve(), env_for(runtime), mode)


if __name__ == '__main__':
    main()
