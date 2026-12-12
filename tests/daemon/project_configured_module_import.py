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
        for source, name in (
            ('import test.answer;\nint main() { return hidden(); }\n', 'hidden'),
            ('int main() { return value(); }\nimport test.answer;\n', 'value'),
        ):
            for path in (scope, independent):
                replace_source(path, 'main.cc', source)
            compare('second', diagnostic=f"use of undeclared identifier '{name}'")
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-import-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve(), env_for(runtime), mode)


if __name__ == '__main__':
    main()
