"""Verify actual linker-input diagnostics through stderr, JSON, and a terminal."""

import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from diagnostics import terminal
from process import Env
from trace_tui import Tui, plain_lines


def check_link_input_failure(env, args, headline, repair=None):
    note = "this invocation links to 'app'"
    expected = f'ycxx: error: {headline}\nnote: {note}\n'
    if repair is not None:
        expected += f'help: {repair}\n'

    for execution in (env.cold, env.daemon):
        environment = dict(execution, LC_ALL='C')
        assert env.cxx(args, env.scope, environment) == (1, b'', expected.encode())
        status, stdout, stderr = env.cxx(['--trace-engine=json', *args], env.scope, environment)
        assert status == 1 and not stdout, (status, stdout, stderr)
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [event for event in records if event.get('error_here')]
        [result] = [record for record in records if 'exit_status' in record]
        assert origin['kind'] == 'LinkInputs' and origin['outcome'] == 'failed' and origin['key'] == 'app', origin
        assert origin['errors'] == result['diagnostics'] == expected and result['exit_status'] == 1, records

    status, colored = terminal(env, args, LC_ALL='C')
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    if repair is not None:
        assert b'\x1b[1;32mhelp' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == expected.encode(), colored

    ui = Tui(env.ycxx, env.scope, dict(env.cold, TERM='xterm-256color', LC_ALL='C'), size=(42, 260),
             command=['cxx', '--trace-engine=interactive', *args])
    fragments = [('31', f'ycxx: error: {headline}'), ('36', f'note: {note}')]
    if repair is not None:
        fragments.append(('32', f'help: {repair}'))

    def selected(out):
        pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
        return ('LinkInputs' in [line.strip() for line in plain_lines(pane)]
                and all(any(re.search(rf'\x1b\[1;{color}m[^\x1b]*' + re.escape(text), line) for line in pane)
                        for color, text in fragments))

    try:
        assert ui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        ui.send(b'x')
        assert ui.read_until(selected, timeout=15), plain_lines(ui.last_frame())
    finally:
        ui.send(b'q')
        status, cooked = ui.wait()
        os.close(ui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
    assert not (env.scope / 'app').exists()


def main(compiler):
    env = Env(os.path.abspath(compiler))
    try:
        (env.scope / 'main.cpp').write_text('int main() { return 0; }\n')
        (env.scope / 'shared.cpp').write_text('extern "C" int probe() { return 4; }\n')
        linux = '--target=x86_64-pc-linux-gnu'
        darwin = '--target=arm64-apple-darwin'
        cases = (
            (linux, ('-nostdlib', '--dynamic-linker', '/lib64/ld-linux-x86-64.so.2'),
             '-shared', 'absent.so', 'shared object',
             'expected a little-endian x86-64 or AArch64 ELF shared object (ET_DYN)'),
            (darwin, ('-nostdlib++',), '-dynamiclib', 'absent.dylib', 'dynamic library',
             'expected a thin arm64 Mach-O dylib'),
        )
        for target, flags, make_shared, filename, kind, decode_error in cases:
            assert env.cxx([target, '-c', 'main.cpp', '-o', 'present.o'], env.scope, env.cold) == (0, b'', b'')
            args = (target, *flags, 'present.o', filename, '-o', 'app')
            check_link_input_failure(env, args, f"cannot read {kind} '{filename}': No such file or directory",
                                     'check the input path, or build the file before linking')
            (env.scope / filename).write_text('not a library')
            check_link_input_failure(env, args, f'{filename}: {decode_error}')
            build = env.cxx([target, make_shared, '-nostdlib', '-fPIC', 'shared.cpp', '-o', filename], env.scope, env.cold)
            assert build == (0, b'', b''), build
            repaired = env.cxx(args, env.scope, env.daemon)
            assert repaired == (0, b'', b'') and (env.scope / 'app').is_file(), repaired
            (env.scope / 'app').unlink()

        # Keep the escaped pathname in the owning event and in the terminal.
        malformed = 'bad\nformat.o'
        repair = 'rebuild this link input for the selected target, or replace it with an intact file'
        (env.scope / malformed).write_bytes(b'\x7fELF')
        check_link_input_failure(env, (linux, '-nostdlib', malformed, '-o', 'app'),
                                 'bad\\u{a}format.o: truncated ELF header', repair)

        probe = env.cxx((linux, '-nostdlib++', 'main.cpp', '-o', 'hosted-probe'), env.scope, env.cold)
        if probe[0] == 1 and b'hosted Linux linking needs a ycxx built on x86-64 Linux' in probe[2]:
            return
        assert probe == (0, b'', b'') and (env.scope / 'hosted-probe').is_file(), probe
        (env.scope / 'main.cpp').write_text('extern "C" int probe();\nint main() { return probe(); }\n')
        hosted = (linux, '-nostdlib++', 'main.cpp', malformed, '-o', 'app')
        check_link_input_failure(env, hosted, 'bad\\u{a}format.o: truncated ELF header', repair)
        assert env.cxx((linux, '-c', 'shared.cpp', '-o', malformed), env.scope, env.cold) == (0, b'', b'')
        assert env.cxx(hosted, env.scope, env.daemon) == (0, b'', b'')
        import platform
        is_native_x86_64_linux = platform.system() == 'Linux' and platform.machine().lower() in ('x86_64', 'amd64')
        if is_native_x86_64_linux:
            assert subprocess.run([env.scope / 'app'], timeout=15).returncode == 4
        (env.scope / 'app').unlink()

        # A text input can still be a real linker script even when the extension is ".o".
        # The script reader accepts absolute paths without whitespace.
        with tempfile.TemporaryDirectory(prefix='ycxx-link-input-', dir='/tmp') as directory:
            script_input = Path(directory) / 'valid.o'
            script_input.write_bytes((env.scope / malformed).read_bytes())
            (env.scope / malformed).write_text(f'INPUT ( {script_input} )\n')
            scripted = env.cxx(hosted, env.scope, env.cold)
            assert scripted == (0, b'', b''), scripted
            if is_native_x86_64_linux:
                assert subprocess.run([env.scope / 'app'], timeout=15).returncode == 4
    finally:
        env.close()


if __name__ == '__main__':
    main(sys.argv[1])
