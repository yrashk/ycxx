"""Check startup order and exactly-once initialization of an imported primary (#2897)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


PROVIDER = '''\
module;
#include "startup.h"
export module test.start;
int state = startup_step(DIGIT);
int next_state = startup_step(4);
int private_value() { return next_state; }
export int value() { return next_state; }
'''

IMPLEMENTATION = '''\
module test.start;
extern "C" int through_implementation() { return private_value(); }
'''

CONSUMER = '''\
#include "startup.h"
import test.start;
int sequence;
int startup_step(int digit) { return sequence = 10 * sequence + digit; }
int second = startup_step(2);
#ifdef CHECK_IMPLICIT_PRIMARY
extern "C" int through_implementation();
#endif
int main() {
#ifdef CHECK_IMPLICIT_PRIMARY
  if (through_implementation() != EXPECT / 10) return 1;
#endif
  return value() != EXPECT / 10 || second != EXPECT || sequence != EXPECT;
}
'''

WITHOUT_IMPORT = '''\
#include "startup.h"
int sequence;
int startup_step(int digit) { return sequence = 10 * sequence + digit; }
int main() { return sequence != EXPECT; }
'''


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    provider = scope / 'provider.cppm'
    (scope / 'startup.h').write_text('int startup_step(int digit);\n', encoding='utf-8')
    (scope / 'consumer.cpp').write_text(CONSUMER, encoding='utf-8')
    (scope / 'implementation.cpp').write_text(IMPLEMENTATION, encoding='utf-8')
    (scope / 'without_import.cpp').write_text(WITHOUT_IMPORT, encoding='utf-8')

    def compile(env, *args):
        built = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        assert built.returncode == 0, (mode, args, built.stderr)

    def run(env, *args):
        compile(env, *args, '-o', 'program')
        executed = subprocess.run([scope / 'program'], cwd=scope, timeout=15)
        assert executed.returncode == 0, (mode, args, executed.returncode)

    try:
        daemon = None
        for digit in (1, 3, 1):
            replace_source(scope, provider.name, PROVIDER.replace('DIGIT', str(digit)))
            provider_sequence = 10 * digit + 4
            expected = f'-DEXPECT={10 * provider_sequence + 2}'
            for env in (resident, cold):
                run(env, expected, 'consumer.cpp', provider.name)
                run(env, expected, provider.name, 'consumer.cpp')
                run(env, expected, '-DCHECK_IMPLICIT_PRIMARY', 'implementation.cpp', 'consumer.cpp', provider.name)
                run(env, expected, '-DCHECK_IMPLICIT_PRIMARY', provider.name, 'consumer.cpp', 'implementation.cpp')

            observed_daemon = daemon_identity(ycxx, scope, resident)
            assert observed_daemon is not None
            if daemon is None:
                daemon = observed_daemon
            assert observed_daemon == daemon

            for env in (resident, cold):
                compile(env, '--precompile', provider.name, '-o', 'test.start.ycmi')
                compile(env, '-c', provider.name, '-o', 'provider.o')
                hidden = provider.with_suffix('.txt')
                provider.replace(hidden)
                try:
                    mapping = '-fmodule-file=test.start=test.start.ycmi'
                    run(env, mapping, expected, 'consumer.cpp', 'provider.o')
                    run(env, mapping, expected, 'provider.o', 'consumer.cpp')
                    run(env, f'-DEXPECT={provider_sequence}', 'without_import.cpp', 'provider.o')
                finally:
                    hidden.replace(provider)
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-startup-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve() / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
