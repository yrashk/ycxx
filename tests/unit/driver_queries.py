"""Check target and resource queries outside any project (#970)."""
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile


LINUX = 'x86_64-pc-linux-gnu'
DARWIN = 'arm64-apple-darwin'
DUMP_MACHINE = '-dumpmachine'
PRINT_INCLUDE = '-print-file-name=include'


def main():
    ycxx, = sys.argv[1:]
    ycxx = Path(ycxx).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-driver-queries-') as temp:
        root = Path(temp)
        scope = root / 'empty'
        scope.mkdir()
        blocked = root / 'blocked-runtime'
        blocked.touch()
        env = dict(os.environ, LC_ALL='C', SDKROOT='', XDG_CACHE_HOME=str(root / 'cache'),
                   YCXX_DAEMON='require', YCXX_RUNTIME_DIR=str(blocked))
        env.pop('YCXX_NO_DAEMON', None)
        env.pop('YCXX_ROOT', None)

        def query_lines(*args, subcmd=('cxx',)):
            result = subprocess.run([ycxx, *subcmd, *args], cwd=scope, env=env,
                                    capture_output=True, text=True, timeout=30)
            lines = result.stdout.splitlines()
            assert result.returncode == 0 and not result.stderr and lines and all(lines), (args, result)
            assert not list(scope.iterdir()), (args, list(scope.iterdir()))
            return lines

        def query(*args):
            lines = query_lines(*args)
            assert len(lines) == 1, (args, lines)
            return lines[0]

        def resource(*args):
            return (scope / query(PRINT_INCLUDE, *args)).resolve()

        ignored = ('missing.cpp', '-o', 'unexpected.o')
        directories = {}
        for triple, flags, header in (
            (LINUX, (f'--target={LINUX}',), 'stddef.h'),
            (DARWIN, ('--target', DARWIN), 'stdarg.h'),
            ('wasm32-unknown-unknown', ('--target=wasm32-unknown-unknown',), 'stddef.h'),
            ('wasm32-wasip1', ('--target=wasm32-wasip1',), 'stddef.h'),
            ('wasm64-unknown-unknown', ('--target=wasm64-unknown-unknown',), 'stddef.h'),
            ('wasm64-wasip1', ('--target=wasm64-wasip1',), 'stddef.h'),
        ):
            assert query(*flags, DUMP_MACHINE) == triple
            directory = resource(*flags)
            assert directory.is_dir() and (directory / header).is_file(), (triple, directory, header)
            directories[triple] = directory
            assert query(*flags, DUMP_MACHINE, *ignored) == triple
            assert resource(*flags, *ignored) == directory
            for options in ((DUMP_MACHINE, PRINT_INCLUDE), (PRINT_INCLUDE, DUMP_MACHINE)):
                assert query(*options, *flags) == triple
                assert query(*options, *ignored, *flags) == triple

        assert query('--target', 'x86_64-linux-gnu', DUMP_MACHINE) == LINUX
        assert query('--target', 'x86_64-linux-gnu.2.28', DUMP_MACHINE) == f'{LINUX}.2.28'
        assert query('--target', 'x86_64-linux-ycxx', DUMP_MACHINE) == 'x86_64-unknown-linux-ycxx'
        assert query('--target', 'aarch64-linux-ycxx', DUMP_MACHINE) == 'aarch64-unknown-linux-ycxx'
        assert query('--target', 'arm64-apple-macos13.2', DUMP_MACHINE) == 'arm64-apple-macos13.2'
        assert query('--target', 'arm64-apple-darwin23', DUMP_MACHINE) == 'arm64-apple-macos14.0'
        assert query('--target', 'wasm32-wasi', DUMP_MACHINE) == 'wasm32-wasip1'
        assert query('--target=wasm32-unknown-wasi', DUMP_MACHINE) == 'wasm32-wasip1'
        assert query('--target=wasm64-wasi', DUMP_MACHINE) == 'wasm64-wasip1'
        assert query('--target', 'wasm64-unknown-wasi', DUMP_MACHINE) == 'wasm64-wasip1'
        assert directories['wasm32-wasip1'] == directories[LINUX], directories
        assert directories['wasm64-wasip1'] == directories[LINUX], directories
        printed = query_lines('--print-targets')
        assert printed == query_lines('-print-targets'), printed
        assert printed == query_lines('--print-targets', subcmd=()), printed
        for expected in (LINUX, 'x86_64-unknown-linux-ycxx', 'aarch64-unknown-linux-gnu',
                         'aarch64-unknown-linux-ycxx', DARWIN,
                         'wasm32-unknown-unknown', 'wasm32-wasip1',
                         'wasm64-unknown-unknown', 'wasm64-wasip1'):
            assert expected in printed, (expected, printed)
        malformed = subprocess.run([ycxx, 'cxx', '--trace-engine=json', DUMP_MACHINE, '--target=invalid'],
                                   cwd=scope, env=env, capture_output=True, text=True, timeout=30)
        assert malformed.returncode == 1 and not malformed.stdout, malformed
        report = json.loads(malformed.stderr)
        assert report['exit_status'] == 1 and "unsupported target 'invalid'\nhelp:" in report['diagnostics'], report
        for expected in printed:
            assert expected in report['diagnostics'], (expected, report['diagnostics'])
        bad_ver = subprocess.run([ycxx, 'cxx', DUMP_MACHINE, '--target=x86_64-linux-gnu.1.0'],
                                 cwd=scope, env=env, capture_output=True, text=True, timeout=30)
        assert bad_ver.returncode == 1 and 'invalid glibc version' in bad_ver.stderr, bad_ver
        assert directories[LINUX] != directories[DARWIN], directories
        # PARITY: by design: these build hosts have configured native defaults.
        machine = platform.machine().lower()
        if sys.platform == 'linux' and machine in ('x86_64', 'amd64'):
            assert query(DUMP_MACHINE) == LINUX and resource() == directories[LINUX]
        if sys.platform == 'darwin' and machine in ('arm64', 'aarch64'):
            assert query(DUMP_MACHINE) == DARWIN and resource() == directories[DARWIN]

        assert set(root.iterdir()) == {scope, blocked}, list(root.iterdir())


if __name__ == '__main__':
    main()
