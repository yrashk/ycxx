"""Check target and resource queries outside any project (#970)."""
import errno
import json
import os
from pathlib import Path
import platform
import pty
import re
import subprocess
import sys
import tempfile


LINUX = 'x86_64-pc-linux-gnu'
DARWIN = 'arm64-apple-darwin'
DUMP_MACHINE = '-dumpmachine'
PRINT_INCLUDE = '-print-file-name=include'


def terminal_query(ycxx, scope, env, flag):
    master, slave = pty.openpty()
    try:
        with os.fdopen(slave, 'wb') as terminal:
            result = subprocess.run([ycxx, 'cxx', DUMP_MACHINE, flag], cwd=scope,
                                    env=dict(env, TERM='xterm-256color', NO_COLOR=''),
                                    stdout=subprocess.PIPE, stderr=terminal, timeout=30)
        assert result.returncode == 1 and not result.stdout, result
        output = bytearray()
        while True:
            try:
                chunk = os.read(master, 4096)
            except OSError as error:
                if error.errno == errno.EIO:
                    break  # Linux reports terminal hangup as EIO.
                raise
            if not chunk:
                break
            output.extend(chunk)
        return bytes(output)
    finally:
        os.close(master)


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

        def query(*args):
            result = subprocess.run([ycxx, 'cxx', *args], cwd=scope, env=env,
                                    capture_output=True, text=True, timeout=30)
            lines = result.stdout.splitlines()
            assert result.returncode == 0 and not result.stderr and len(lines) == 1 and lines[0], (args, result)
            assert not list(scope.iterdir()), (args, list(scope.iterdir()))
            return lines[0]

        def resource(*args):
            return (scope / query(PRINT_INCLUDE, *args)).resolve()

        ignored = ('missing.cpp', '-o', 'unexpected.o')
        directories = {}
        for triple, flags, header in (
            (LINUX, (f'--target={LINUX}',), 'stddef.h'),
            (DARWIN, ('--target', DARWIN), 'stdarg.h'),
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
        def malformed(flag, *trace):
            result = subprocess.run([ycxx, 'cxx', *trace, DUMP_MACHINE, flag], cwd=scope, env=env,
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode == 1 and not result.stdout, result
            return result.stderr

        for flag, cause, repairs in (
            ('--target=invalid', "unsupported target 'invalid'", (DARWIN, LINUX)),
            ('-fcheck-policy', "unsupported option '-fcheck-policy'", ("use '-fcheck-policies'",)),
        ):
            report = malformed(flag)
            assert f'ycxx: error: {cause}\nhelp:' in report and all(repair in report for repair in repairs), report
            colored = terminal_query(ycxx, scope, env, flag)
            assert b'\x1b[1;31merror\x1b[0m' in colored and b'\x1b[1;32mhelp\x1b[0m' in colored, colored
            plain = re.sub(rb'\x1b\[[0-9;]*m', b'', colored).replace(b'\r\n', b'\n')
            assert plain == report.encode(), colored
            records = [json.loads(line) for line in malformed(flag, '--trace-engine=json').splitlines()]
            event, result, summary = records
            assert (event['kind'], event['key'], event['outcome']) == ('DriverQuery', 'ycxx cxx query', 'failed'), event
            assert event['error_here'] and event['errors'] == report and 'span' not in event, event
            assert result == {'exit_status': 1, 'diagnostics': report}, result
            assert summary['summary']['executed'] == 0 and summary['summary']['events'] == 1, summary
            streamed = malformed(flag, '--trace-engine=stream')
            rows = streamed.splitlines()
            [origin] = [i for i, row in enumerate(rows) if 'DriverQuery(ycxx cxx query) failed' in row]
            assert rows[origin].endswith('← error here'), streamed
            detail = ['    ' + line for line in report.splitlines()]
            assert rows[origin + 1:origin + 1 + len(detail)] == detail, streamed
            assert '1 failed' in streamed and report in streamed, streamed

        assert query('--trace-engine=json', f'--target={LINUX}', DUMP_MACHINE, '-fcheck-policies') == LINUX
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
