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
  export TYPE value(int argument) noexcept { return argument + 1; }
}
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
