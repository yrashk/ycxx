"""Check deterministic primary-interface production across requests and processes (#2878)."""

from pathlib import Path
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


SOURCE = '''\
module;
#include "setting.h"
export module example.artifact;
namespace example {
  export VALUE_TYPE value(int argument) noexcept { return argument + 1; }
}
'''


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-interface-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        scope = Path(temporary).resolve()
        (scope / '.ycxx').mkdir()
        (scope / 'provider.cppm').write_text(SOURCE, encoding='utf-8')
        (scope / 'setting.h').write_text('#define VALUE_TYPE int\n', encoding='utf-8')
        resident = env_for(runtime)
        independent = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
        independent['YCXX_NO_DAEMON'] = '1'

        def produce(env, *args):
            output = scope / 'output.ycmi'
            output.unlink(missing_ok=True)
            result = run_client(ycxx, scope, env, 'cxx', '--precompile', '-std=c++26',
                                'provider.cppm', '-o', output.name, *args)
            assert result.returncode == 0, result.stderr
            artifact = output.read_bytes()
            assert artifact.startswith(b'ycxxBMI\x02'), artifact[:8]
            return artifact

        try:
            first = produce(resident)
            daemon = daemon_identity(ycxx, scope, resident)
            assert daemon is not None
            assert produce(independent) == first
            replace_source(scope, 'provider.cppm', SOURCE.replace('argument + 1', 'argument + 2'))
            assert produce(resident) == produce(independent) == first
            replace_source(scope, 'setting.h', '#define VALUE_TYPE long\n')
            assert produce(resident) == produce(independent) != first
            replace_source(scope, 'setting.h', '#define VALUE_TYPE int\n')
            assert produce(resident) == produce(independent) == first

            formats = {
                produce(independent, f'--target={target}', f'-fcompat={mode}')
                for target in ('x86_64-pc-linux-gnu', 'aarch64-unknown-linux-gnu', 'arm64-apple-darwin')
                for mode in ('spec', 'gcc', 'clang')
            }
            assert len(formats) == 9
            unversioned = produce(independent, '--target=x86_64-pc-linux-gnu')
            assert produce(independent, '--target=x86_64-unknown-linux-ycxx') != unversioned
            assert produce(independent, '--target=x86_64-pc-linux-gnu.2.34') != unversioned
            assert produce(independent, '-fno-exceptions') != first
            assert produce(independent, '-fno-rtti') != first

            replace_source(scope, 'provider.cppm', SOURCE.replace('namespace example', 'inline namespace example'))
            for env in (resident, independent):
                invalid = run_client(ycxx, scope, env, 'cxx', '--precompile', 'provider.cppm')
                assert invalid.returncode == 1, invalid.stderr
                assert 'requires a primary module interface with supported exports and compiled dependencies' in invalid.stderr, invalid.stderr
                assert not (scope / 'provider.ycmi').exists()
            replace_source(scope, 'provider.cppm', SOURCE)
            assert produce(resident) == produce(independent) == first

            replace_source(scope, 'provider.cppm', 'export module example.artifact;\n')
            assert produce(resident) == produce(independent) != first
            replace_source(scope, 'provider.cppm', 'int value();\n')
            invalid = run_client(ycxx, scope, resident, 'cxx', '--precompile', 'provider.cppm')
            assert invalid.returncode == 1 and 'requires a primary module interface' in invalid.stderr
            assert not (scope / 'provider.ycmi').exists()
            assert daemon_identity(ycxx, scope, resident) == daemon
        finally:
            run_client(ycxx, scope, resident, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
