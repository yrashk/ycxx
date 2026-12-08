"""Explain linker symbol failures and keep the explanation when reusing the failure."""

import json
import os
import re
import sys

from diagnostics import terminal
from process import Env
from project_build import traced_build
from trace_tui import Tui, plain_lines


REPORT_STYLES = {'ycxx:': ('31', 'error'), 'note:': ('36', 'note'), 'help:': ('32', 'help')}


def check_selected(env, args, report, execution, owner, outcome):
    # Fit each report line in the detail pane, which starts at 60% of the terminal width.
    report_lines = report.splitlines()
    columns = 3 * (len(max(report_lines, key=len)) + 4)
    expected = [re.compile(rf'\x1b\[1;{REPORT_STYLES[line.partition(" ")[0]][0]}m[^\x1b]*' + re.escape(line))
                for line in report_lines]
    ui = Tui(env.ycxx, env.scope, dict(execution, LC_ALL='C', TERM='xterm-256color'), size=(36, columns),
             command=['cxx', '--trace-engine=interactive', *args])

    def selected(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        lines = [line.strip() for line in plain_lines(pane)]
        if owner not in lines or outcome not in lines:
            return False
        return any(all(pattern.search(row) for pattern, row in zip(expected, pane[start:start + len(expected)],
                                                                   strict=True))
                   for start in range(len(pane) - len(expected) + 1))

    try:
        assert ui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        ui.send(b'x')
        assert ui.read_until(selected, timeout=15), plain_lines(ui.last_frame())
    finally:
        ui.send(b'q')
        status, cooked = ui.wait()
        os.close(ui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_failure(env, args, output, linker_name, symbol='load_config(int)', referencing='main.o'):
    note = (f"'{referencing}' references this symbol while linking '{output}'" if referencing is not None
            else f"the symbol is required while linking '{output}'")
    rendered = f"'{symbol}'" if linker_name is None else f"'{symbol}' (linker name {linker_name})"
    report = (f"ycxx: error: undefined symbol {rendered}: no linked input provides a matching definition\n"
              f'note: {note}\n'
              'help: Add the source or object file that defines this symbol. If you already linked its definition, '
              "check that its signature and language linkage match the declaration.\n")
    check_link_report(env, args, output, report)


def check_link_report(env, args, output, report):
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
    assert status == 1, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report.encode(), colored
    for plain, styled in zip(report.splitlines(), colored.splitlines(), strict=True):
        color, label = REPORT_STYLES[plain.partition(' ')[0]]
        assert f'\x1b[1;{color}m{label}'.encode() in styled, (plain, styled)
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


def check_wasm(env):
    publish = env.scope / 'publish.cpp'
    publish.write_text('int publish(int);\nextern "C" int run(int v) { return publish(v); }\n')
    (env.scope / 'unused.cpp').write_text('int publish(int);\nint unused() { return publish(0); }\n')
    definition = env.scope / 'provider.cpp'
    for architecture in ('wasm32', 'wasm64'):
        flags = [f'--target={architecture}-unknown-unknown', '-ffreestanding', '-fno-exceptions', '-fno-rtti',
                 '-nostdlib', '-Wl,--no-entry', '-Wl,--export=run']
        output = f'{architecture}-publish.wasm'
        definition.write_text('int publish(long v) { return static_cast<int>(v); }\n')
        args = [*flags, 'unused.cpp', publish.name, definition.name, '-o', output]
        check_failure(env, args, output, "'_Z7publishi'", 'publish(int)', 'publish.o')

        allowed = [*flags, '-Wl,--allow-undefined', publish.name, '-o', output]
        assert env.cxx(allowed, env.scope, env.cold) == (0, b'', b'')
        assert (env.scope / output).read_bytes().startswith(b'\0asm'), output

        definition.write_text('int publish(int v) { return v; }\n')
        assert env.cxx(args, env.scope, env.daemon) == (0, b'', b'')
        assert (env.scope / output).read_bytes().startswith(b'\0asm'), output

    (env.scope / 'root.cpp').write_text('extern "C" int run() { return 0; }\n')
    forced = ['--target=wasm32-unknown-unknown', '-ffreestanding', '-nostdlib', '-Wl,--no-entry', '-Wl,--export=run',
              '-Wl,--export=_Z7publishi', 'unused.cpp', 'root.cpp', '-o', 'forced.wasm']
    check_failure(env, forced, 'forced.wasm', "'_Z7publishi'", 'publish(int)', None)

    explicit_data = env.scope / 'forced-payload.cpp'
    explicit_data.write_text('extern int payload;\nint unused() { return payload; }\nextern "C" int run() { return 0; }\n')
    forced_data = ['--target=wasm32-unknown-unknown', '-ffreestanding', '-nostdlib', '-Wl,--no-entry', '-Wl,--export=run',
                   explicit_data.name, '-o', 'forced-payload.wasm']
    check_failure(env, ['-Wl,--export=payload', *forced_data], 'forced-payload.wasm', None, 'payload', None)
    assert env.cxx(forced_data, env.scope, env.cold) == (0, b'', b'')
    assert (env.scope / 'forced-payload.wasm').read_bytes().startswith(b'\0asm')

    data = env.scope / 'data-user.cpp'
    data.write_text('extern int payload;\nextern "C" int run() { return payload; }\n')
    args = ['--target=wasm32-unknown-unknown', '-ffreestanding', '-nostdlib', '-Wl,--no-entry', '-Wl,--export=run',
            data.name, '-o', 'payload.wasm']
    check_failure(env, args, 'payload.wasm', None, 'payload', 'data-user.o')
    data.write_text('int payload = 1;\nextern "C" int run() { return payload; }\n')
    assert env.cxx(args, env.scope, env.cold) == (0, b'', b'')
    assert (env.scope / 'payload.wasm').read_bytes().startswith(b'\0asm')


def check_wasm_duplicate_definitions(env):
    def duplicate_report(symbol, first_input, second_input):
        return (
            f'ycxx: error: duplicate symbol {symbol}: two linked inputs define this symbol\n'
            f'note: the first definition is in {first_input}\n'
            f'note: the second definition is in {second_input}\n'
            'help: Link exactly one definition of this symbol. Remove a repeated input or, if both definitions are '
            'needed, give them distinct names or internal linkage where appropriate.\n'
        )

    first = env.scope / 'first.cpp'
    second = env.scope / 'second.cpp'
    cases = (
        ('wasm32', 'int publish(int n) { return n; }\nextern "C" int run() { return publish(1); }\n',
         'int publish(int n) { return n + 1; }\n', "'publish(int)' (linker name '_Z7publishi')"),
        ('wasm64', 'int payload = 1;\nextern "C" int run() { return payload; }\n',
         'int payload = 2;\n', "'payload'"),
    )
    for architecture, caller, competing_definition, symbol in cases:
        first.write_text(caller)
        second.write_text(competing_definition)
        output = f'{architecture}-duplicate.wasm'
        flags = [f'--target={architecture}-unknown-unknown', '-ffreestanding', '-nostdlib',
                 '-Wl,--no-entry', '-Wl,--export=run', first.name]
        report = duplicate_report(symbol, "'first.o'", "'second.o'")
        check_link_report(env, [*flags, second.name, '-o', output], output, report)
        assert env.cxx([*flags, '-o', output], env.scope, env.daemon) == (0, b'', b'')
        assert (env.scope / output).read_bytes().startswith(b'\0asm'), output

    architecture, caller, competing_definition, symbol = cases[0]
    left = env.scope / 'left'
    right = env.scope / 'right'
    left.mkdir()
    right.mkdir()
    (left / 'shared.cpp').write_text(caller)
    (right / 'shared.cpp').write_text(competing_definition)
    args = [f'--target={architecture}-unknown-unknown', '-ffreestanding', '-nostdlib', '-Wl,--no-entry',
            '-Wl,--export=run', 'left/shared.cpp', 'right/shared.cpp', '-o', 'same-name.wasm']
    report = duplicate_report(symbol, "'shared.o' (input #1)", "'shared.o' (input #2)")
    check_link_report(env, args, 'same-name.wasm', report)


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
        check_wasm(env)
        check_wasm_duplicate_definitions(env)
        check_project_order(env)
    finally:
        env.close()


if __name__ == '__main__':
    main(sys.argv[1])
