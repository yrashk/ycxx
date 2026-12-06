"""Check driver diagnostics when a local compiler cannot reserve its worker stacks."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

from diagnostics import terminal as compiler_terminal
from trace_tui import Tui, plain_lines


def main(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-worker-startup-') as directory:
        scope = Path(directory)
        (scope / 'input.cpp').write_text('int main() { return 0; }\n')
        # Eight workers each reserve a 256 MiB stack. One still fits, even with the
        # interactive compiler thread. Limit only this child and suppress test core files.
        launcher = scope / 'limited-ycxx'
        launcher.write_text(f'''#!{sys.executable}
import os
import resource
import sys
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
limit = 1 << 30
resource.setrlimit(resource.RLIMIT_AS, (limit, limit))
compiler = {ycxx!r}
os.execv(compiler, [compiler, *sys.argv[1:]])
''')
        launcher.chmod(0o700)
        env = dict(os.environ, YCXX_THREADS='8', YCXX_TRACE_ENGINE='0', NO_COLOR='', TERM='xterm-256color')
        env.pop('YCXX_CHAOS_SEED', None)
        args = ['cxx', '--no-daemon', '--target=x86_64-pc-linux-gnu', '-ffreestanding', '-fsyntax-only', 'input.cpp']

        def invoke(threads, *flags):
            return subprocess.run([launcher, *args, *flags], cwd=scope, env=dict(env, YCXX_THREADS=threads),
                                  capture_output=True, text=True, encoding='utf-8', timeout=30)

        plain = invoke('8')
        headline = 'ycxx cxx: error: cannot start the compiler pool with 8 worker threads:'
        help_text = 'help: retry with YCXX_THREADS=1, or free host resources before retrying'
        assert plain.returncode == 2 and not plain.stdout, plain
        assert plain.stderr.startswith(headline) and help_text in plain.stderr, plain.stderr

        colored = invoke('8', '-fcolor-diagnostics')
        assert colored.returncode == 2 and '\x1b[1;31merror' in colored.stderr and '\x1b[1;32mhelp' in colored.stderr, colored
        terse = invoke('8', '-fcolor-diagnostics', '-fdiagnostics-plain-output')
        assert terse.returncode == 2 and terse.stderr.startswith(headline) and terse.stderr.count('\n') == 1, terse

        invalid = invoke('8', '-fcheck-policy', '-fcolor-diagnostics', '-fdiagnostics-plain-output')
        assert (invalid.returncode, invalid.stdout, invalid.stderr) == (2, '', terse.stderr), invalid
        client = SimpleNamespace(ycxx=launcher, scope=scope, daemon=env)
        assert compiler_terminal(client, [*args[1:], '-fcheck-policy', '-fdiagnostics-color=never']) == (
            2, plain.stderr.encode())

        traced = invoke('8', '--trace-engine=json', '-fcolor-diagnostics')
        assert traced.returncode == 2 and not traced.stdout, traced
        records = [json.loads(line) for line in traced.stderr.splitlines()]
        [event] = [item for item in records if item.get('kind') == 'CompilerWorkers']
        [answer] = [item for item in records if 'exit_status' in item]
        assert event['outcome'] == 'failed' and 'span' not in event, event
        assert event['errors'] == answer['diagnostics'] == plain.stderr and answer['exit_status'] == 2, records

        terminal = Tui(str(launcher), scope, env, 'input.cpp', size=(40, 200), options=('--no-daemon', '-ffreestanding'))

        def displays_failure(output):
            frame = Tui.frame_of(output)
            return (any('\x1b[1;31m' in line and 'cannot start the compiler pool' in line for line in frame)
                    and any('\x1b[1;32m' in line and 'retry with YCXX_THREADS=1' in line for line in frame))

        try:
            assert terminal.read_until(lambda output: b'the build has ended' in output, timeout=15), terminal.out
            terminal.send(b'x')
            assert terminal.read_until(displays_failure, timeout=15), plain_lines(terminal.last_frame())
        finally:
            try:
                terminal.send(b'q')
                status, cooked = terminal.wait()
            finally:
                os.close(terminal.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 2 and cooked, (status, cooked)

        retry = invoke('1')
        assert retry.returncode == 0 and not retry.stderr, retry


if __name__ == '__main__':
    main(str(Path(sys.argv[1]).resolve()))
