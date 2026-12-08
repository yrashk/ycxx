"""Explain unresolved native-link symbols and keep the explanation when reusing the failure."""

import json
import os
import re
import sys

from diagnostics import terminal
from process import Env
from project_build import traced_build
from trace_tui import Tui, plain_lines


def check_selected(env, args, report, execution, owner, outcome):
    # Fit each report line in the detail pane, which starts at 60% of the terminal width.
    columns = 3 * (len(max(report.splitlines(), key=len)) + 4)
    ui = Tui(env.ycxx, env.scope, dict(execution, LC_ALL='C', TERM='xterm-256color'), size=(36, columns),
             command=['cxx', '--trace-engine=interactive', *args])

    def selected(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        lines = [line.strip() for line in plain_lines(pane)]
        return (owner in lines and outcome in lines
                and all(any(re.search(rf'\x1b\[1;{color}m[^\x1b]*' + re.escape(line), row) for row in pane)
                        for color, line in zip(('31', '36', '32'), report.splitlines(), strict=True)))

    try:
        assert ui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        ui.send(b'x')
        assert ui.read_until(selected, timeout=15), plain_lines(ui.last_frame())
    finally:
        ui.send(b'q')
        status, cooked = ui.wait()
        os.close(ui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_failure(env, args, output, linker_name):
    report = (f"ycxx: error: undefined symbol 'load_config(int)' (linker name {linker_name}): "
              'no linked input provides a matching definition\n'
              f"note: 'main.o' references this symbol while linking '{output}'\n"
              'help: Add the source or object file that defines this symbol. If you already linked its definition, '
              "check that its signature and language linkage match the declaration.\n")
    cold = dict(env.cold, LC_ALL='C')
    resident = dict(env.daemon, LC_ALL='C')
    for execution, owner, outcome in ((cold, 'Link', 'executed'), (resident, 'Link', 'executed'),
                                      (resident, 'Build', 'reused')):
        status, stdout, stderr = env.cxx(['--trace-engine=json', *args], env.scope, execution)
        assert (status, stdout) == (1, b''), (status, stdout, stderr)
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [event for event in records if event.get('error_here')]
        [result] = [record for record in records if 'exit_status' in record]
        assert (origin['kind'], origin['outcome']) == (owner, outcome), origin
        assert origin['errors'] == result['diagnostics'] == report and result['exit_status'] == 1, (
            origin['errors'], result['diagnostics'], report, result['exit_status'])

    for execution in (cold, resident):
        assert env.cxx(args, env.scope, execution) == (1, b'', report.encode())
    status, colored = terminal(env, args, LC_ALL='C')
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    assert b'\x1b[1;32mhelp' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report.encode(), colored
    check_selected(env, args, report, cold, 'Link', '● executed')
    check_selected(env, args, report, resident, 'Build', '○ reused')
    assert not (env.scope / output).exists()


def check_project_order(env):
    project = env.scope / 'project'
    project.mkdir()
    (project / 'build.ycxx').write_text('cpp.executable "app" { sources = ["main.cpp", "other.cpp"] }\n')
    (project / 'main.cpp').write_text('int alpha() { return 1; }\nint beta() { return 2; }\n'
                                     'int main() { return alpha() + beta(); }\n')
    (project / 'other.cpp').write_text('int alpha() { return 3; }\nint beta() { return 4; }\n')
    summary, events = traced_build(env.ycxx, project, env.daemon, 'Darwin project duplicate symbols',
                                   '--target=arm64-apple-darwin', succeeds=False)
    first, second = summary['diagnostics']
    assert first.startswith("duplicate symbol 'alpha()'") and second.startswith("duplicate symbol 'beta()'"), summary
    [origin] = [event for event in events if event.get('error_here')]
    assert origin['kind'] == 'Link' and origin['errors'] == f'ycxx: error: {first}\nycxx: error: {second}\n', origin


def check_explicit_dynamic(env):
    (env.scope / 'main.cpp').write_text('int load_config(int);\nint main() { return load_config(1); }\n')
    definition = env.scope / 'config.cpp'
    for target, loader, prefix in (
        ('x86_64-pc-linux-gnu', '/lib64/ld-linux-x86-64.so.2', 'x86'),
        ('aarch64-unknown-linux-gnu', '/lib/ld-linux-aarch64.so.1', 'arm'),
    ):
        provider = f'lib{prefix}-config.so'
        output = f'{prefix}-dynamic-app'
        shared = [f'--target={target}', '-shared', '-nostdlib', '-fPIC', 'config.cpp', '-o', provider]
        args = [f'--target={target}', '-nostdlib', f'--dynamic-linker={loader}', 'main.cpp', provider, '-o', output]
        definition.write_text('int load_config(long mode) { return static_cast<int>(mode); }\n')
        assert env.cxx(shared, env.scope, env.daemon) == (0, b'', b'')
        check_failure(env, args, output, "'_Z11load_configi'")
        definition.write_text('int load_config(int mode) { return mode; }\n')
        assert env.cxx(shared, env.scope, env.daemon) == (0, b'', b'')
        corrected = env.cxx(args, env.scope, env.daemon)
        assert corrected == (0, b'', b'') and (env.scope / output).stat().st_size > 0, corrected


def main(compiler):
    env = Env(os.path.abspath(compiler))
    try:
        definition = env.scope / 'config.cpp'
        cases = (
            ('x86_64-pc-linux-gnu', ('-nostdlib',), 'x86-app', "'_Z11load_configi'"),
            ('aarch64-unknown-linux-gnu', ('-nostdlib',), 'arm-app', "'_Z11load_configi'"),
            ('arm64-apple-darwin', ('-dynamiclib', '-nostdlib', '-fPIC'), 'app.dylib', '__Z11load_configi'),
        )
        for target, options, output, linker_name in cases:
            # The Mach-O dylib linker can bind a private definition directly.
            visibility = '[[gnu::visibility("hidden")]] ' if '-dynamiclib' in options else ''
            (env.scope / 'main.cpp').write_text(
                f'{visibility}int load_config(int);\nint main() {{ return load_config(1); }}\n')
            args = [f'--target={target}', *options, 'main.cpp', 'config.cpp', '-o', output]
            definition.write_text(f'{visibility}int load_config(long mode) {{ return static_cast<int>(mode); }}\n')
            check_failure(env, args, output, linker_name)
            definition.write_text(f'{visibility}int load_config(int mode) {{ return mode; }}\n')
            corrected = env.cxx(args, env.scope, env.daemon)
            assert corrected == (0, b'', b'') and (env.scope / output).stat().st_size > 0, corrected
        check_explicit_dynamic(env)
        check_project_order(env)
    finally:
        env.close()


if __name__ == '__main__':
    main(sys.argv[1])
