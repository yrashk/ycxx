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


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-loader-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, root / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
