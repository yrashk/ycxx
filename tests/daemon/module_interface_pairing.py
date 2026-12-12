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
    (scope / 'unchecked.cpp').write_text('import pairing;\nint main() { return result() != 7; }\n', encoding='utf-8')
    mapping = '-fmodule-file=pairing=provider.ycmi'

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if diagnostic:
            assert result.returncode == 1 and all(text in result.stderr for text in diagnostic), (args, result.stderr)
        else:
            assert result.returncode == 0, (args, result.stderr)

    def build_provider(basename, result_type, value, reorder=False):
        declarations = (f'export {result_type} result() {{ return {value}; }}', 'export int unused() { return 4; }')
        if reorder:
            declarations = tuple(reversed(declarations))
        provider.write_text('\n'.join(('export module pairing;', *declarations, '')), encoding='utf-8')
        run(cold, '--precompile', provider.name, '-o', f'{basename}.ycmi')
        run(cold, '-c', provider.name, '-o', f'{basename}.o')

    def link(env, consumer, obj, *, diagnostic=None, body_edit=False, flags=()):
        program = scope / 'program'
        program.unlink(missing_ok=True)
        run(env, *flags, *consumer, obj, '-o', program.name, diagnostic=diagnostic)
        if diagnostic:
            assert not program.exists(), (consumer, obj)
        else:
            args = [program, 'edited'] if body_edit else [program]
            subprocess.run(args, cwd=scope, check=True, timeout=15)

    try:
        build_provider('provider', 'short', 7)
        build_provider('body', 'short', 17)
        build_provider('reordered', 'short', 7, reorder=True)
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
        replace_object('reordered')
        for env in (resident, cold):
            link(env, source, active.name)
            link(env, separate, active.name)
        replace_object('changed')
        for env in (resident, cold):
            diagnostic = ('compiled module interface mismatch', 'pairing', active.name)
            link(env, source, active.name, diagnostic=diagnostic)
            link(env, separate, active.name, diagnostic=diagnostic)
        replace_object('provider')

        def replace_interface(content):
            stage = scope / 'provider.next'
            stage.write_bytes(content)
            stage.replace(scope / 'provider.ycmi')

        replace_interface((scope / 'changed.ycmi').read_bytes())
        for env in (resident, cold):
            link(env, (mapping, 'unchecked.cpp'), active.name,
                 diagnostic=('compiled module interface mismatch', 'pairing', active.name))
            link(env, separate, active.name)
        replace_interface(original)

        marker = b'__ycxx_module.1.have.'
        provider_object = (scope / 'provider.o').read_bytes()
        assert provider_object.count(marker) == 1
        (scope / 'malformed.o').write_bytes(provider_object.replace(marker, b'__ycxx_module.!.have.'))
        for name, first, second in (('match.a', 'provider.o', 'changed.o'),
                                    ('stale.a', 'changed.o', 'provider.o'),
                                    ('malformed.a', 'malformed.o', 'provider.o'),
                                    ('unused_malformed.a', 'provider.o', 'malformed.o')):
            subprocess.run([ar, 'rcs', name, first, second], cwd=scope, check=True, timeout=15)
        link_flags = ((), ('-nostdlib',)) if sys.platform.startswith('linux') else ((),)
        for flags in link_flags:
            for env in (resident, cold):
                link(env, source, 'match.a', flags=flags)
                link(env, separate, 'unused_malformed.a', flags=flags)
                link(env, separate, 'stale.a', flags=flags,
                     diagnostic=('compiled module interface mismatch', 'stale.a', 'changed.o'))
                link(env, source, 'malformed.a', flags=flags,
                     diagnostic=('malformed native module declaration metadata', 'malformed.a', 'malformed.o'))
        assert daemon_identity(ycxx, scope, resident) == daemon
        link(resident, source, active.name)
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
