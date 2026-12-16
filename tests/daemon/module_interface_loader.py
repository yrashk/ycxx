"""Verify separate-invocation primary interface loading and resident invalidation (#2878)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from runtime_dir import runtime_root


PROVIDER = '''\
export module example.artifact;
namespace example {
  export TYPE value(int argument) noexcept;
  TYPE value(int argument) noexcept { return argument + 1; }
}
export int implementation_value();
export int operator""_amount(unsigned long long argument) { return static_cast<int>(argument); }
'''

CONSUMER = '''\
import example.artifact;
static_assert(sizeof(TYPE) == sizeof(long));
static_assert(sizeof(example::value(0)) == sizeof(short));
static_assert(noexcept(example::value(0)));
int main() { return example::value(41) != 42 || 42_amount != 42; }
'''


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    (scope / 'provider.cppm').write_text(PROVIDER, encoding='utf-8')
    (scope / 'consumer.cpp').write_text(CONSUMER, encoding='utf-8')
    artifact = scope / 'module interface.ycmi'
    mapping = f'-fmodule-file=example.artifact={artifact.name}'

    def run(env, *args, diagnostic=None, mode_=mode):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode_}', *args)
        if diagnostic is None:
            assert result.returncode == 0, (args, result.stderr)
        else:
            assert result.returncode == 1 and diagnostic in result.stderr, (args, result.stderr)
        return result

    def replace(content):
        stage = artifact.with_suffix('.next')
        stage.write_bytes(content)
        stage.replace(artifact)

    def check_consumer(env, diagnostic=None):
        run(env, '-DTYPE=long', mapping, '-fsyntax-only', 'consumer.cpp', diagnostic=diagnostic)

    try:
        run(cold, '--precompile', '-DTYPE=short', 'provider.cppm', '-o', artifact.name)
        original = artifact.read_bytes()
        run(cold, '--precompile', '-DTYPE=long', 'provider.cppm', '-o', 'long.ycmi')
        changed = (scope / 'long.ycmi').read_bytes()
        run(cold, '-c', '-DTYPE=short', 'provider.cppm', '-o', 'provider.o')
        run(cold, '-c', '-DTYPE=long', 'provider.cppm', '-o', 'long-provider.o')
        (scope / 'provider.cppm').write_text(
            PROVIDER.replace('  TYPE value(int argument) noexcept { return argument + 1; }\n', ''), encoding='utf-8')
        run(cold, '--precompile', '-DTYPE=short', 'provider.cppm', '-o', 'declared.ycmi')
        declaration_only = (scope / 'declared.ycmi').read_bytes()
        assert declaration_only != original
        legacy_artifacts = []
        for unprojected in ('int hidden() { return 7; }',
                            'using Hidden = int;',
                            'namespace example { using Deep = long; }'):
            (scope / 'provider.cppm').write_text(PROVIDER + '\n' + unprojected + '\n', encoding='utf-8')
            run(cold, '--precompile', '-DTYPE=short', 'provider.cppm', '-o', 'legacy.ycmi')
            legacy = (scope / 'legacy.ycmi').read_bytes()
            assert legacy.startswith(b'ycxxBMI\x01')
            legacy_artifacts.append(legacy)
        assert original.startswith(b'ycxxBMI\x02')
        (scope / 'provider.cppm').unlink()

        alternate = '-fmodule-file=example.artifact=long.ycmi'
        for env in (resident, cold):
            check_consumer(env)
            run(env, '-DTYPE=long', alternate, '-fsyntax-only', 'consumer.cpp', diagnostic='static assertion')
            check_consumer(env)
            run(env, '-DTYPE=long', mapping, mapping, '-fsyntax-only', 'consumer.cpp')
            run(env, '-DTYPE=long', mapping, alternate, '-fsyntax-only', 'consumer.cpp',
                diagnostic='ambiguous configured providers')
            run(env, '-DTYPE=long', mapping, 'consumer.cpp', 'provider.o', '-o', 'program')
            result = subprocess.run([scope / 'program'], cwd=scope, timeout=15)
            assert result.returncode == 0, result.returncode
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None

        replace(changed)
        for env in (resident, cold):
            check_consumer(env, 'static assertion')
        replace(original)
        for env in (resident, cold):
            check_consumer(env)
        binding = (7).to_bytes(8, 'little') + b'example'
        orphan = original.replace(binding, (7).to_bytes(8, 'little') + b'a::deep', 1)
        assert orphan != original
        for broken in (b'not a module interface', original[:-1], orphan):
            replace(broken)
            for env in (resident, cold):
                check_consumer(env, 'invalid compiled module interface')
        artifact.unlink()
        for env in (resident, cold):
            check_consumer(env, 'cannot read compiled module interface')
        replace(original)
        assert daemon_identity(ycxx, scope, resident) == daemon
        check_consumer(resident)

        for flag, mismatch in (
            ('-fno-exceptions', 'exceptions'),
            ('-fno-rtti', 'RTTI'),
            ('--target=wasm32-unknown-unknown', 'target'),
        ):
            run(cold, '-DTYPE=long', mapping, '-fsyntax-only', 'consumer.cpp', flag, diagnostic=mismatch)
        run(cold, '-DTYPE=long', mapping, '-fsyntax-only', 'consumer.cpp',
            diagnostic='compatibility mode', mode_='clang' if mode != 'clang' else 'gcc')
        run(resident, '-DTYPE=long', mapping, '-c', '-MD', 'consumer.cpp', '-o', 'consumer.o')
        assert artifact.name.replace(' ', '\\ ') in (scope / 'consumer.d').read_text(encoding='utf-8')

        implementation = scope / 'implementation.cpp'
        implementation.write_text('''\
module example.artifact;
static_assert(__is_same(decltype(example::value(0)), short));
int implementation_value() { return example::value(41); }
''', encoding='utf-8')
        (scope / 'implementation_consumer.cpp').write_text('''\
import example.artifact;
int main() { return implementation_value() != 42; }
''', encoding='utf-8')
        for env in (resident, cold):
            run(env, mapping, '-c', '-MD', implementation.name, '-o', 'implementation.o')
            assert artifact.name.replace(' ', '\\ ') in (scope / 'implementation.d').read_text(encoding='utf-8')
            run(env, mapping, 'implementation_consumer.cpp', 'implementation.o', 'provider.o', '-o', 'program')
            subprocess.run([scope / 'program'], cwd=scope, check=True, timeout=15)
            run(env, mapping, alternate, '-fsyntax-only', implementation.name, diagnostic='ambiguous configured providers')

        replace(changed)
        for env in (resident, cold):
            run(env, mapping, '-fsyntax-only', implementation.name, diagnostic='static assertion')
            run(env, mapping, '-c', 'implementation_consumer.cpp', '-o', 'changed-consumer.o')
            (scope / 'program').unlink(missing_ok=True)
            run(env, 'changed-consumer.o', 'implementation.o', 'long-provider.o', '-o', 'program',
                diagnostic='compiled module interface mismatch')
            assert not (scope / 'program').exists()
        artifact.unlink()
        for env in (resident, cold):
            run(env, mapping, '-fsyntax-only', implementation.name, diagnostic='cannot read compiled module interface')
        replace(original)
        for env in (resident, cold):
            run(env, mapping, '-fsyntax-only', implementation.name)

        for legacy in legacy_artifacts:
            replace(legacy)
            for env in (resident, cold):
                check_consumer(env)
                run(env, '-DTYPE=long', mapping, 'consumer.cpp', 'provider.o', '-o', 'legacy-program')
                assert subprocess.run([scope / 'legacy-program'], cwd=scope, timeout=15).returncode == 0
                run(env, mapping, '-fsyntax-only', implementation.name,
                    diagnostic='compiled interface lacks implicit primary binding information')

        for definition in (
            'namespace example { short value(int) noexcept { return 7; } }',
            'short example::value(int) noexcept { return 7; }',
        ):
            implementation.write_text('module example.artifact;\n' + definition + '\n', encoding='utf-8')
            for content in (original, declaration_only, original):
                replace(content)
                for env in (resident, cold):
                    run(env, mapping, '-fsyntax-only', implementation.name,
                        diagnostic='redefinition' if content == original else None)

        implementation.write_text('module example.artifact;\nimport example.artifact;\n', encoding='utf-8')
        for env in (resident, cold):
            diagnostic = 'a module unit cannot import its own primary interface by name'
            result = run(env, mapping, '-fsyntax-only', implementation.name, diagnostic=diagnostic)
            assert result.stderr.count(': error:') == 1 and f'{implementation.name}:2:1:' in result.stderr, result.stderr
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def check_inline_namespace(ycxx, scope, resident, mode):
    scope.mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    provider = '''\
export module example.inline_scope;
namespace outer { inline namespace v1 { export int value(int n) { return n + 1; } } }
export int implementation_value();
'''
    module_import = 'import example.inline_scope;\n'
    files = {
        'provider.cppm': provider,
        'consumer.cpp': module_import + 'using outer::value;\nint main() { return value(41) != 42; }\n',
        'qualified.cpp': module_import + 'int main() { return outer::v1::value(41) != 42; }\n',
        'implementation.cpp': 'module example.inline_scope;\n'
                              'int implementation_value() { return outer::value(41); }\n',
        'implementation-consumer.cpp': module_import + 'int main() { return implementation_value() != 42; }\n',
        'bridge.cppm': 'export module example.inline_bridge;\n' + module_import +
                       'namespace bridge { inline namespace v2 { export int call() { return outer::value(41); } } }\n',
        'bridge-consumer.cpp': 'import example.inline_bridge;\nint main() { return bridge::call() != 42; }\n',
    }
    for name, text in files.items():
        (scope / name).write_text(text, encoding='utf-8')
    artifact = scope / 'inline.ycmi'
    mapping = '-fmodule-file=example.inline_scope=inline.ycmi'
    bridge_mapping = '-fmodule-file=example.inline_bridge=bridge.ycmi'

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if diagnostic:
            assert result.returncode == 1 and diagnostic in result.stderr, (mode, args, result.stderr)
        else:
            assert result.returncode == 0, (mode, args, result.stderr)

    def replace(content):
        stage = artifact.with_suffix('.next')
        stage.write_bytes(content)
        stage.replace(artifact)

    def link_and_run(env, caller, *objects):
        program = scope / 'program'
        program.unlink(missing_ok=True)
        run(env, mapping, caller, *objects, '-o', program.name)
        assert subprocess.run([program], cwd=scope, timeout=15).returncode == 0, mode

    try:
        run(cold, '--precompile', 'provider.cppm', '-o', artifact.name)
        with_inline = artifact.read_bytes()
        assert with_inline.startswith(b'ycxxBMI\x05')
        run(cold, '-c', 'provider.cppm', '-o', 'provider.o')
        run(cold, '--precompile', mapping, 'bridge.cppm', '-o', 'bridge.ycmi')
        assert (scope / 'bridge.ycmi').read_bytes().startswith(b'ycxxBMI\x05')
        run(cold, mapping, '-c', 'bridge.cppm', '-o', 'bridge.o')
        (scope / 'bridge.cppm').unlink()
        (scope / 'provider.cppm').write_text(provider.replace('inline namespace', 'namespace'), encoding='utf-8')
        run(cold, '--precompile', 'provider.cppm', '-o', 'ordinary.ycmi')
        ordinary = (scope / 'ordinary.ycmi').read_bytes()
        assert ordinary.startswith(b'ycxxBMI\x02')
        run(cold, '-c', 'provider.cppm', '-o', 'ordinary-provider.o')
        (scope / 'provider.cppm').unlink()
        for provider_object in ('provider.o', 'ordinary-provider.o'):
            symbols = subprocess.check_output(['nm', provider_object], cwd=scope, text=True, timeout=15)
            definitions = {fields[-1].lstrip('_') for fields in map(str.split, symbols.splitlines())
                           if len(fields) >= 2 and fields[-2] == 'T'}
            assert 'ZN5outer2v1W7exampleW12inline_scope5valueEi' in definitions, (mode, provider_object, symbols)

        for env in (resident, cold):
            link_and_run(env, 'consumer.cpp', 'provider.o')
            link_and_run(env, 'qualified.cpp', 'provider.o')
            run(env, mapping, '-c', 'implementation.cpp', '-o', 'implementation.o')
            link_and_run(env, 'implementation-consumer.cpp', 'implementation.o', 'provider.o')
            run(env, mapping, bridge_mapping, 'bridge-consumer.cpp', 'bridge.o', 'provider.o', '-o', 'bridge-program')
            assert subprocess.run([scope / 'bridge-program'], cwd=scope, timeout=15).returncode == 0, mode
            (scope / 'program').unlink()
            run(env, mapping, 'qualified.cpp', 'ordinary-provider.o', '-o', 'program',
                diagnostic='compiled module interface mismatch')
            assert not (scope / 'program').exists()
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None

        replace(ordinary)
        for env in (resident, cold):
            run(env, mapping, '-fsyntax-only', 'consumer.cpp', diagnostic="no member named 'value'")
            run(env, mapping, '-fsyntax-only', 'implementation.cpp', diagnostic="no member named 'value'")
            link_and_run(env, 'qualified.cpp', 'ordinary-provider.o')
            diagnostic = None if mode == 'clang' else 'has a different declaration fingerprint'
            run(env, mapping, bridge_mapping, '-fsyntax-only', 'bridge-consumer.cpp',
                diagnostic=diagnostic)
            if mode == 'clang':
                (scope / 'stale-program').unlink(missing_ok=True)
                run(env, mapping, bridge_mapping, 'bridge-consumer.cpp', 'bridge.o', 'ordinary-provider.o',
                    '-o', 'stale-program', diagnostic='compiled module interface mismatch')
                assert not (scope / 'stale-program').exists()

        marker = b'outer::v1'
        assert with_inline.endswith(marker)
        for damaged in (with_inline[:-1], with_inline[:-len(marker)] + b'outer::v2'):
            replace(damaged)
            for env in (resident, cold):
                run(env, mapping, '-fsyntax-only', 'qualified.cpp', diagnostic='invalid compiled module interface')

        replace(with_inline)
        for env in (resident, cold):
            link_and_run(env, 'consumer.cpp', 'provider.o')
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-loader-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, root / mode, env_for(runtime), mode)
            check_inline_namespace(ycxx, root / ('inline-' + mode), env_for(runtime), mode)


if __name__ == '__main__':
    main()
