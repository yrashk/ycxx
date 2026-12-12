"""Check native compiled-interface and selected provider-object agreement (#2903)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from runtime_dir import runtime_root


def check(ycxx, ar, scope, resident, mode):
    scope.mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    provider = scope / 'provider.cppm'
    (scope / 'consumer.cpp').write_text('''\
import pairing;
static_assert(__is_same(decltype(result()), short));
int main(int argc, char**) { return result() != (argc == 1 ? 7 : 17); }
''', encoding='utf-8')
    mapping = '-fmodule-file=pairing=provider.ycmi'

    def run(env, *args, rejects=False):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if rejects:
            assert result.returncode == 1 and 'compiled module interface mismatch' in result.stderr, (args, result.stderr)
            assert 'pairing' in result.stderr, result.stderr
        else:
            assert result.returncode == 0, (args, result.stderr)

    def build_provider(basename, result_type, value):
        provider.write_text(f'export module pairing;\nexport {result_type} result() {{ return {value}; }}\n',
                            encoding='utf-8')
        run(cold, '--precompile', provider.name, '-o', f'{basename}.ycmi')
        run(cold, '-c', provider.name, '-o', f'{basename}.o')

    def link(env, consumer, obj, *, rejects=False, body_edit=False):
        program = scope / 'program'
        program.unlink(missing_ok=True)
        run(env, *consumer, obj, '-o', program.name, rejects=rejects)
        if rejects:
            assert not program.exists(), (consumer, obj)
        else:
            args = [program, 'edited'] if body_edit else [program]
            subprocess.run(args, cwd=scope, check=True, timeout=15)

    try:
        build_provider('provider', 'short', 7)
        build_provider('body', 'short', 17)
        build_provider('changed', 'long', 65543)
        provider.unlink()
        original = (scope / 'provider.ycmi').read_bytes()
        assert original == (scope / 'body.ycmi').read_bytes()
        assert original != (scope / 'changed.ycmi').read_bytes()

        run(cold, mapping, '-c', 'consumer.cpp', '-o', 'consumer.o')
        source = (mapping, 'consumer.cpp')
        separate = ('consumer.o',)
        active = scope / 'selected.o'

        def replace_object(basename):
            stage = active.with_suffix('.next')
            stage.write_bytes((scope / f'{basename}.o').read_bytes())
            stage.replace(active)

        replace_object('provider')
        for env in (resident, cold):
            link(env, source, active.name)
            link(env, separate, active.name)
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None

        replace_object('body')
        for env in (resident, cold):
            link(env, source, active.name, body_edit=True)
            link(env, separate, active.name, body_edit=True)
        replace_object('changed')
        for env in (resident, cold):
            link(env, source, active.name, rejects=True)
            link(env, separate, active.name, rejects=True)
        replace_object('provider')

        for name, first, second in (('match.a', 'provider.o', 'changed.o'),
                                    ('stale.a', 'changed.o', 'provider.o')):
            subprocess.run([ar, 'rcs', name, first, second], cwd=scope, check=True, timeout=15)
        for env in (resident, cold):
            link(env, source, 'match.a')
            link(env, separate, 'stale.a', rejects=True)
        assert daemon_identity(ycxx, scope, resident) == daemon
        link(resident, separate, active.name)
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    ar = sys.argv[2]
    with tempfile.TemporaryDirectory(prefix='ycxx-module-pairing-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, ar, root / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
