"""Cold and resident project builds agree across source and generator edits (#1255)."""

import json
import os
from pathlib import Path
import pty
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time

from runtime_dir import idle_exit, runtime_root
from trace_tui import Tui, plain_lines


GENERATOR = r'''
IFS= read -r value < "$1" || exit 5
if [ "$value" = slow ]; then
    /bin/sleep 1
    value=11
fi
if [ "$value" = rejected ]; then
    printf 'partial\n' > "$2"
    printf 'schema rejected\n' >&2
    exit 7
fi
case "$value" in
    quiet) exit 7 ;;
    signal) kill -TERM "$$" ;;
    missing) printf 'int wire() { return 0; }\n' > "$2"; exit 0 ;;
    directory) printf 'int wire() { return 0; }\n' > "$2"; /bin/mkdir "$3"; exit $? ;;
    alias) printf 'int wire() { return 0; }\n' > "$2"; /bin/ln "$2" "$3"; exit $? ;;
esac
printf 'int wire() { return %s; }\n' "$value" > "$2" || exit 5
printf 'inline int header_value() { return 5; }\n' > "$3"
'''
WIRE_OUTPUTS = '    outputs = { source = "wire.cc" header = "wire.h" }'


def run_client(ycxx, cwd, env, *args):
    return subprocess.run([ycxx, *args], cwd=cwd, env=env, capture_output=True,
                          text=True, encoding='utf-8', timeout=120)


def terminal_command(ycxx, scope, env, *args):
    master, slave = pty.openpty()
    try:
        # Keep the slave until the master is drained. A short-lived child can close its
        # descriptor before the first read. Capture stdout separately so it cannot stall stderr.
        with tempfile.TemporaryFile() as output, subprocess.Popen(
                [ycxx, *args], cwd=scope, env=env, stdout=output, stderr=slave) as client:
            deadline = time.monotonic() + 30
            pieces = []
            while True:
                running = client.poll() is None
                remaining = deadline - time.monotonic()
                if running and remaining <= 0:
                    client.kill()
                    client.wait(timeout=5)
                    running = False
                delay = min(0.05, remaining) if running else 0
                if select.select([master], [], [], delay)[0]:
                    piece = os.read(master, 4096)
                    if not piece:
                        break
                    pieces.append(piece)
                elif not running:
                    break
            status = client.wait(timeout=5)
            output.seek(0)
            return status, output.read(), b''.join(pieces)
    finally:
        os.close(slave)
        os.close(master)


def terminal_build(ycxx, scope, env, *args):
    return terminal_command(ycxx, scope, env, 'build', 'app', *args)


def prepare(scope):
    (scope / '.ycxx').mkdir()
    (scope / 'include').mkdir()
    (scope / 'fallback').mkdir()
    (scope / 'fallback' / 'config.h').write_text('#define CONFIG 3\n')
    (scope / 'core.cc').write_text('int core() { return 2; }\n')
    (scope / 'main.cc').write_text('''\
#include <config.h>
#include "wire.h"
int core();
int wire();
int main() { return core() + wire() + header_value() + CONFIG; }
''')
    (scope / 'build.ycxx').write_text(f'''\
generate "wire" {{
    tool = "/bin/sh"
    args = ["-c", {json.dumps(GENERATOR)}, "generator",
            input("input"), output("source"), output("header")]
    inputs = {{ input = "schema.txt" }}
{WIRE_OUTPUTS}
}}
cpp.library "core" {{
    sources = ["core.cc"]
    public_include_dirs = ["include", "fallback"]
}}
cpp.executable "app" {{
    sources = ["main.cc", artifact("wire", "source")]
    generated_headers = [artifact("wire", "header")]
    deps = ["core"]
}}
''')
    (scope / 'schema.txt').write_text('7\n')


def traced_build(ycxx, scope, env, label, *args, succeeds=True, output='.ycxx/out/app', target='app'):
    p = run_client(ycxx, scope, env, 'build', target, '--trace-engine=json', *args)
    assert (p.returncode == 0) == succeeds, (label, p.returncode, p.stderr[-5000:])
    try:
        records = [json.loads(line) for line in p.stderr.splitlines() if line.strip()]
    except ValueError as error:
        raise AssertionError((label, 'stderr is not JSON Lines', p.stderr[-5000:])) from error
    assert records and all(isinstance(record, dict) for record in records), (label, records)
    summary = records[-1]
    assert summary.get('status') == p.returncode, (label, summary)
    assert type(summary.get('actions_executed')) is int, (label, summary)
    assert isinstance(summary.get('diagnostics'), list), (label, summary)
    if succeeds:
        assert (scope / summary['output']).resolve() == scope / output, (label, summary)
    return summary, records


def tu_outcomes(events, file):
    return {event['outcome'] for event in events
            if event.get('kind') == 'Tu' and Path(event['key']).name == file}


def action_keys(events, kind, outcome='executed'):
    return sorted(event['key'] for event in events
                  if event.get('kind') == kind and event.get('outcome') == outcome)


def check_cold_actions(summary, events):
    packages = action_keys(events, 'RulePackage')
    failed = action_keys(events, 'RulePackage', 'failed')
    assert len(packages) == 1, (packages, failed)
    if sys.platform == 'linux':
        assert not failed, (packages, failed)
    assert all(key.startswith('standard/rules via ') for key in packages + failed), (packages, failed)
    assert action_keys(events, 'RuleWorker') == ['app', 'core', 'wire'], events
    assert action_keys(events, 'ExternalAction') == ['wire'], events
    assert summary['actions_executed'] == 5 + len(failed), summary


def check_wire_action(summary, events, outcome='executed'):
    assert summary['actions_executed'] == 1, summary
    assert action_keys(events, 'ExternalAction', outcome) == ['wire'], events


def check_wire_failure(summary, events, status, cause, *evidence, line=1, output=None):
    check_wire_action(summary, events, 'failed')
    assert summary['status'] == status, summary
    event, = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('outcome') == 'failed']
    source, token = (WIRE_OUTPUTS, f'"{output}"') if output else ('generate "wire" {', 'generate')
    column = source.index(token) + 1
    headline = f"build.ycxx:{line}:{column}: error: generator 'wire' {cause}"
    report, = [diagnostic for diagnostic in summary['diagnostics'] if diagnostic.startswith(headline)]
    assert event['errors'] == report, (event, report)
    assert event['span'] == {'file': 'build.ycxx', 'line': line, 'column': column,
                             'end_line': line, 'end_column': column + len(token)}, event
    marker = ' ' * (column - 1) + '^' + '~' * (len(token) - 1)
    assert f'  {line} | {source}\n    | {marker}\n' in report, report
    assert 'note: tool "/bin/sh" for build target "app"' in report, report
    assert all(text in report for text in evidence), report
    return report


def check_wire_output_terminal(ycxx, scope, env, report, *, has_source=True, generator='wire'):
    plain = run_client(ycxx, scope, env, 'build', 'app')
    assert plain.returncode == 1 and not plain.stdout and report in plain.stderr, plain
    colored_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    status, stdout, ansi = terminal_build(ycxx, scope, colored_env)
    assert status == 1 and not stdout, (status, stdout, ansi)
    assert all(style in ansi for style in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), ansi
    assert report.rstrip() in '\n'.join(plain_lines(ansi.decode().splitlines())), ansi

    headline = report.splitlines()[0]
    note = next(line for line in report.splitlines() if 'note: ' in line)
    help_line = next(line for line in report.splitlines() if line.startswith('help: '))
    browser = Tui(str(ycxx), scope, colored_env, size=(39, 340), command=['build', 'app', '--trace-engine=interactive'])

    def generator_has_failed(out):
        tree = [row.partition('│')[0] for row in Tui.frame_of(out)]
        return any(f'ExternalAction({generator}) failed' in row for row in plain_lines(tree))

    def output_is_visible(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        caret = any('\x1b[1;31m' in row and '^~~~~~~~' in row for row in pane)
        return ('ExternalAction' in [line.strip() for line in plain_lines(pane)]
                and any(f'\x1b[1;31m{headline}\x1b[0m' in row for row in pane)
                and any(f'\x1b[1;36m{note}\x1b[0m' in row for row in pane)
                and any(f'\x1b[1;32m{help_line}\x1b[0m' in row for row in pane)
                and caret == has_source)

    try:
        assert browser.read_until(generator_has_failed, timeout=15), plain_lines(browser.last_frame())
        browser.send(b'x')
        assert browser.read_until(output_is_visible, timeout=15), plain_lines(browser.last_frame())
    finally:
        browser.send(b'q')
        status, cooked = browser.wait()
        os.close(browser.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_wire_output_escaping(ycxx, scope, env):
    manifest = scope / 'build.ycxx'
    original = manifest.read_bytes()
    try:
        renamed = (original.replace(b'source = "wire.cc"', b'"first\\noutput" = "wire.cc"')
                   .replace(b'output("source")', b'output("first\\noutput")')
                   .replace(b'artifact("wire", "source")', b'artifact("wire", "first\\noutput")'))
        manifest.write_bytes(renamed)
        (scope / 'schema.txt').write_text('alias\n')
        summary, events = traced_build(ycxx, scope, env, 'quoted alias binding', succeeds=False)
        [report] = summary['diagnostics']
        assert r"note: the same file also supplies output 'first\u{a}output' (" in report, report
        assert "first\noutput" not in report, report
        assert any(event.get('kind') == 'ExternalAction' and event.get('errors') == report for event in events), events

        manifest.write_bytes(original.replace(b'header = "wire.h"', b'header = "wire\\n.h"'))
        (scope / 'schema.txt').write_text('directory\n')
        summary, events = traced_build(ycxx, scope, env, 'quoted output filename', succeeds=False)
        [report] = summary['diagnostics']
        assert r'note: action output is not a regular file: wire\u{a}.h' in report, report
        assert 'wire\n.h' not in report, report
        assert any(event.get('kind') == 'ExternalAction' and event.get('errors') == report for event in events), events
    finally:
        manifest.write_bytes(original)


def check_program(executable, expected):
    p = subprocess.run([executable], cwd=executable.parent, capture_output=True, timeout=30)
    assert p.returncode == expected, (executable, expected, p.returncode, p.stderr)


def check_edit_sequence(ycxx, scope, env):
    prepare(scope)
    executable = scope / '.ycxx' / 'out' / 'app'
    schema = scope / 'schema.txt'
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 0 and 'needs a current rule result' in preview.stdout, preview
    assert not list((scope / '.ycxx').iterdir()), 'cold preview wrote workspace build state'
    tree = run_client(ycxx, scope, env, 'show', 'app', '--tree')
    assert tree.returncode == 0 and 'Partial tree' in tree.stdout, tree
    summary, events = traced_build(ycxx, scope, env, 'first build')
    check_cold_actions(summary, events)
    assert 'executed' in tu_outcomes(events, 'main.cc'), 'no native main.cc evaluation on first build'
    check_program(executable, 17)
    first = executable.read_bytes()
    installed_at = executable.stat().st_mtime_ns

    summary, events = traced_build(ycxx, scope, env, 'unchanged build')
    assert summary['actions_executed'] == 0, summary
    assert 'executed' not in tu_outcomes(events, 'main.cc'), 'unchanged native compile executed'
    assert executable.read_bytes() == first, 'unchanged build produced different executable bytes'
    assert executable.stat().st_mtime_ns == installed_at, 'unchanged build replaced the file'
    tree = run_client(ycxx, scope, env, 'show', 'app', '--tree')
    assert tree.returncode == 0 and tree.stdout.startswith('"app"\n'), tree
    assert '"core"' in tree.stdout and '"wire"' in tree.stdout and 'shown above' in tree.stdout, tree
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 0 and 'Reuse results from generator "wire"' in preview.stdout, preview
    assert 'Reuse linked executable' in preview.stdout, preview
    unchanged = run_client(ycxx, scope, env, 'build', 'app')
    assert unchanged.returncode == 0 and unchanged.stdout == f'{executable}\n', unchanged
    assert unchanged.stderr.startswith('app is up to date (') and '\x1b' not in unchanged.stderr, unchanged

    executable.unlink()
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 0 and 'Restore missing executable' in preview.stdout, preview
    assert not executable.exists(), 'preview restored the missing output'
    restore = run_client(ycxx, scope, env, 'build', 'app')
    assert restore.returncode == 0 and restore.stdout == f'{executable}\n', restore
    assert restore.stderr.startswith('Restored outputs for app ('), restore
    assert executable.read_bytes() == first, 'restore changed executable bytes'

    # The workspace reserves its output directory. A symlink must not redirect publication.
    out = executable.parent
    saved = out.with_name('out-saved')
    out.rename(saved)
    with tempfile.TemporaryDirectory(prefix='ycxx-outside-') as outside:
        sentinel = Path(outside, 'app')
        sentinel.write_bytes(b'outside the workspace')
        out.symlink_to(outside, target_is_directory=True)
        try:
            summary, _ = traced_build(ycxx, scope, env, 'redirected output directory', succeeds=False)
            assert any('expected a build directory' in diagnostic for diagnostic in summary['diagnostics']), summary
            assert sentinel.read_bytes() == b'outside the workspace'
        finally:
            out.unlink()
            saved.rename(out)

    schema.write_text('11\n')
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 0 and 'Run generator "wire"' in preview.stdout, preview
    assert 'after generated inputs are available' in preview.stdout, preview
    assert executable.read_bytes() == first, 'changed-input preview published an executable'
    summary, events = traced_build(ycxx, scope, env, 'generator edit')
    check_wire_action(summary, events)
    assert 'executed' in tu_outcomes(events, 'wire.cc'), 'changed generated source did not recompile'
    main = tu_outcomes(events, 'main.cc')
    assert main and main <= {'reused', 'verified', 'durable'}, ('unchanged header did not cut off main.cc', main)
    check_program(executable, 21)

    (scope / 'include' / 'config.h').write_text('#define CONFIG 13\n')
    _, events = traced_build(ycxx, scope, env, 'header shadow')
    assert 'executed' in tu_outcomes(events, 'main.cc'), 'new earlier include did not invalidate main.cc'
    check_program(executable, 31)
    incremental = executable.read_bytes()

    manifest = scope / 'build.ycxx'
    manifest.write_text('\r\n\r' + manifest.read_text())
    summary, _ = traced_build(ycxx, scope, env, 'generator declaration moved')
    assert summary['actions_executed'] == 0, summary

    for value, status, cause, evidence in (
        ('rejected', 7, 'exited with status 7', ('note: tool stderr: "schema rejected"',)),
        ('quiet', 7, 'exited with status 7', ()),
        ('signal', 128 + signal.SIGTERM, 'was terminated by SIGTERM', ()),
    ):
        schema.write_text(value + '\n')
        summary, events = traced_build(ycxx, scope, env, value, succeeds=False)
        check_wire_failure(summary, events, status, cause, *evidence, line=3)
        assert executable.read_bytes() == incremental, 'failed generator replaced the last successful output'

    other_output_column = WIRE_OUTPUTS.index('"wire.cc"') + 1
    other_output_marker = ' ' * (other_output_column - 1) + '^~~~~~~~~'
    for value, cause, evidence in (
        ('missing', 'did not produce required output',
         ('help: make the tool write to "outputs/wire.h" before returning successfully',)),
        ('directory', 'could not collect required output',
         ('note: action output is not a regular file: wire.h',
          'help: make the tool write a regular file at "outputs/wire.h"')),
        ('alias', 'could not collect required output',
         (f'build.ycxx:8:{other_output_column}: '
          'note: the same file also supplies output \'source\' ("wire.cc")',
          f'  8 | {WIRE_OUTPUTS}\n    | {other_output_marker}\n',
          'help: make the tool write each declared output to a separate regular file')),
    ):
        schema.write_text(value + '\n')
        summary, events = traced_build(ycxx, scope, env, value, succeeds=False)
        report = check_wire_failure(summary, events, 1, f"{cause} 'header' (\"wire.h\")", *evidence,
                                    line=8, output='wire.h')
        check_wire_output_terminal(ycxx, scope, env, report)
        assert executable.read_bytes() == incremental, 'failed output collection replaced the last successful output'
    check_wire_output_escaping(ycxx, scope, env)
    assert executable.read_bytes() == incremental, 'failed output collection replaced the last successful output'
    check_program(executable, 31)
    schema.write_text('slow\n')
    terminal_env = dict(env, TERM='xterm')
    terminal_env.pop('NO_COLOR', None)
    status, output, log = terminal_build(ycxx, scope, terminal_env)
    assert status == 0 and output.decode() == f'{executable}\n', (status, log)
    assert b'Running build tools' in log and b'\r\x1b[2K' in log, log
    assert b'\x1b[32mBuilt app' in log, log
    status, _, log = terminal_build(ycxx, scope, dict(terminal_env, NO_COLOR='1'))
    assert status == 0 and b'up to date' in log and b'\x1b[32m' not in log, log
    status, _, log = terminal_build(ycxx, scope, dict(terminal_env, TERM='dumb'))
    assert status == 0 and b'up to date' in log and b'\x1b' not in log, log
    schema.write_text('11\n')
    return executable, incremental


def env_for(runtime):
    drop = {'YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_NO_WATCH', 'YCXX_ROOT', 'YCXX_TRACE_ENGINE'}
    env = {key: value for key, value in os.environ.items() if key not in drop}
    env.update(YCXX_RUNTIME_DIR=runtime, YCXX_DAEMON_IDLE_EXIT=idle_exit(120),
               YCXX_DAEMON='require', YCXX_THREADS='2')
    return env


def daemon_identity(ycxx, scope, env):
    status = run_client(ycxx, scope, env, 'ctl', 'status')
    if status.returncode != 0:
        return None
    fields = dict(line.split(': ', 1) for line in status.stdout.splitlines() if ': ' in line)
    return fields['root'], int(fields['pid'])


def check_nested_scope(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-nested-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        checkout = Path(workspace).resolve()
        (checkout / '.git').mkdir()
        scope = checkout / 'nested'
        scope.mkdir()
        (scope / 'main.cc').write_text('int main() { return 0; }\n')
        (scope / 'build.ycxx').write_text('cpp.executable "app" { sources = ["main.cc"] }\n')
        env = env_for(runtime)
        try:
            first, _ = traced_build(ycxx, scope, env, 'nested first build')
            # Status discovers the root without starting a daemon. The first build has now
            # created .ycxx, so also look for a daemon the build may have started at .git.
            first_daemon = daemon_identity(ycxx, scope, env)
            enclosing_daemon = daemon_identity(ycxx, checkout, env)
            second, _ = traced_build(ycxx, scope, env, 'nested unchanged build')
            second_daemon = daemon_identity(ycxx, scope, env)
            actions = first['actions_executed'], second['actions_executed']
            assert first_daemon is not None and first_daemon[0] == str(scope), (
                'first build did not start the nested daemon', first_daemon, enclosing_daemon, actions)
            assert enclosing_daemon is None, ('enclosing daemon started', enclosing_daemon)
            assert second_daemon == first_daemon, ('nested daemon changed', first_daemon, second_daemon)
            assert actions[0] > 0 and actions[1] == 0, ('nested first and unchanged build actions', actions)
        finally:
            for root in (scope, checkout):
                run_client(ycxx, root, env, 'ctl', 'shutdown', '--root', str(root))


def check_publication_terminal(ycxx, scope, env, expected):
    terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    status, stdout, colored = terminal_build(ycxx, scope, terminal_env)
    assert status == 1 and not stdout, (status, stdout, colored)
    assert b'\x1b[1;31merror' in colored and b'\x1b[1;32mhelp' in colored, colored
    uncolored = '\n'.join(plain_lines(colored.decode().splitlines())) + '\n'
    assert expected in uncolored, uncolored


def check_publication_stream(ycxx, scope, env, expected):
    result = run_client(ycxx, scope, env, 'build', 'app', '--trace-engine=stream')
    assert result.returncode == 1 and not result.stdout, result
    rows = result.stderr.splitlines()
    [origin] = [index for index, row in enumerate(rows)
                if 'ProjectPublication(app) failed' in row and row.endswith('← error here')]
    expected_lines = expected.splitlines()
    assert [row.lstrip() for row in rows[origin + 1:origin + 1 + len(expected_lines)]] == expected_lines, result


def check_publication_tui(ycxx, scope, env, cause, repair):
    terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    terminal = Tui(str(ycxx), scope, terminal_env, size=(42, 340),
                   command=['build', 'app', '--trace-engine=interactive'])

    def publication_is_visible(out):
        pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
        rows = [line.strip() for line in plain_lines(pane)]
        # The detail pane can wrap even inside a filename. The CLI and JSON checks pin exact spacing.
        details = ''.join(''.join(rows).split())
        return ('ProjectPublication' in rows
                and any('\x1b[1;31m' in line and "cannot publish target 'app'" in line for line in pane)
                and ''.join(cause.split()) in details
                and any('\x1b[1;32m' in line and repair in line for line in pane))

    try:
        assert terminal.read_until(lambda out: b'ycxx trace' in out and out.endswith(b'\x1b[?25l'), timeout=15)
        before = len(terminal.out)
        terminal.send(b'x')
        assert terminal.read_until(lambda out: len(out) > before and out.endswith(b'\x1b[?25l')
                                   and publication_is_visible(out), timeout=15), plain_lines(terminal.last_frame())
    finally:
        terminal.send(b'q')
        status, cooked = terminal.wait()
        os.close(terminal.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_workspace_directory_trace(ycxx, scope, env, headline, note, help_line):
    colored_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    report = f'{headline}\n{note}\n{help_line}\n'
    status, output, ansi = terminal_build(ycxx, scope, colored_env)
    assert status == 1 and not output, (status, output, ansi)
    assert all(style in ansi for style in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), ansi
    assert report.rstrip() in '\n'.join(plain_lines(ansi.decode().splitlines())), ansi

    trace = Tui(str(ycxx), scope, colored_env, size=(35, 270), command=['build', 'app', '--trace-engine=interactive'])

    def setup_has_failed(output):
        tree = [row.partition('│')[0] for row in Tui.frame_of(output)]
        return any('BuildDirectory(app) failed' in row for row in plain_lines(tree))

    def selected_setup(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]

        def painted_text(color):
            start = f'\x1b[1;{color}m'
            return ''.join(row.partition(start)[2].partition('\x1b[0m')[0] for row in pane)

        # Keep whitespace from inside each color span. The pane may wrap within an absolute path.
        return ('BuildDirectory' in [row.strip() for row in plain_lines(pane)]
                and headline in painted_text(31) and note in painted_text(36) and help_line in painted_text(32))

    try:
        assert trace.read_until(setup_has_failed, timeout=15), plain_lines(trace.last_frame())
        trace.send(b'x')
        assert trace.read_until(selected_setup, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_blocked_build_directory(ycxx):
    with (tempfile.TemporaryDirectory(prefix='ycxx-blocked-build-') as workspace,
          tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime):
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        directory = scope / '.ycxx'
        original = scope / 'saved-marker'
        data = b'preserve the file that blocks project state\n'
        directory.write_bytes(data)
        (scope / 'build.ycxx').write_text('cpp.executable "app" { sources = ["app.cpp"] }\n')
        (scope / 'app.cpp').write_text('int main() { return 0; }\n')

        headline = f'ycxx: error: build directory "{directory}" is occupied by a regular file'
        note = 'note: while preparing to run tools for build target "app"'
        help_line = 'help: move the existing entry aside so ycxx can create the directory, then retry the build'
        report = f'{headline}\n{note}\n{help_line}\n'
        try:
            plain = run_client(ycxx, scope, env, 'build', 'app')
            assert plain.returncode == 1 and not plain.stdout and plain.stderr.startswith(report), plain
            assert plain.stderr.count('build directory') == 1 and 'RulePackage' not in plain.stderr, plain

            summary, events = traced_build(ycxx, scope, env, 'file blocks workspace build directory', succeeds=False)
            [origin] = [event for event in events if event.get('error_here')]
            assert (origin['kind'], origin['key'], origin['outcome']) == ('BuildDirectory', 'app', 'failed'), origin
            assert origin['errors'] == report and 'span' not in origin, origin
            assert summary['diagnostics'] == [report] and summary['actions_executed'] == 0, summary
            assert not any(event.get('kind') == 'RulePackage' for event in events), events

            check_workspace_directory_trace(ycxx, scope, env, headline, note, help_line)
            assert directory.read_bytes() == data

            directory.rename(original)
            directory.symlink_to(original)
            link = run_client(ycxx, scope, env, 'build', 'app')
            assert link.returncode == 1 and 'is occupied by a symbolic link' in link.stderr, link
            assert directory.readlink() == original and original.read_bytes() == data
            directory.unlink()

            directory.mkdir()
            jobs = directory / 'jobs'
            jobs.write_bytes(data)
            blocked_jobs = run_client(ycxx, scope, env, 'build', 'app')
            assert blocked_jobs.returncode == 1, blocked_jobs
            assert f'build directory "{jobs}" is occupied by a regular file' in blocked_jobs.stderr, blocked_jobs
            assert jobs.read_bytes() == data
            jobs.unlink()

            # By design, a privileged test process can create the jobs directory despite these permissions.
            if os.geteuid() != 0:
                directory.chmod(0o500)
                try:
                    read_only, events = traced_build(ycxx, scope, env, 'workspace prohibits creating jobs', succeeds=False)
                    [permission_report] = read_only['diagnostics']
                    headline, related, repair = permission_report.splitlines()
                    assert headline.startswith(f'ycxx: error: cannot prepare build directory "{jobs}"'), permission_report
                    assert 'check the permissions on this path and its parent directory' in repair, permission_report
                    [origin] = [event for event in events if event.get('error_here')]
                    assert origin['kind'] == 'BuildDirectory' and origin['errors'] == permission_report, origin
                    check_workspace_directory_trace(ycxx, scope, env, headline, related, repair)
                finally:
                    directory.chmod(0o700)

            repaired, _ = traced_build(ycxx, scope, env, 'move the blocking file and retry')
            assert not repaired['diagnostics'] and original.read_bytes() == data, repaired
            check_program(directory / 'out' / 'app', 0)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_publication_diagnostic(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-publication-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        (scope / 'build.ycxx').write_text('cpp.executable "app" { sources = ["main.cpp"] }\n')
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        destination = scope / '.ycxx' / 'out' / 'app'
        destination.mkdir(parents=True)
        existing_file = destination / 'keep.txt'
        existing_file.write_text('existing data')
        env = env_for(runtime)
        try:
            result = run_client(ycxx, scope, env, 'build', 'app')
            expected = (f"ycxx build: error: cannot publish target 'app': the executable destination '{destination}' is a directory\n"
                        "help: move the directory out of the executable destination, then run the build again\n")
            assert result.returncode == 1 and not result.stdout and result.stderr.startswith(expected), result.stderr
            assert result.stderr.removeprefix(expected).startswith('Build failed · app ('), result.stderr
            summary, events = traced_build(ycxx, scope, env, 'blocked executable publication', succeeds=False)
            assert summary['diagnostics'] == [expected], summary
            [event] = [event for event in events if event.get('kind') == 'ProjectPublication']
            assert event['key'] == 'app' and event['outcome'] == 'failed' and event['errors'] == expected, event
            assert event['error_here'] and 'span' not in event, event

            check_publication_terminal(ycxx, scope, env, expected)
            check_publication_stream(ycxx, scope, env, expected)
            check_publication_tui(ycxx, scope, env, f"the executable destination '{destination}' is a directory",
                                  'move the directory')

            moved = destination.with_name('kept-directory')
            destination.rename(moved)
            traced_build(ycxx, scope, env, 'publish after moving the directory')
            assert destination.is_file() and (moved / existing_file.name).read_text() == 'existing data'
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_publication_escaped_path(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-publication-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        root = Path(workspace).resolve()
        # PARITY: by design: check raw non-UTF-8 bytes on Linux and ASCII controls on both hosts.
        trailing_byte = b'\xff' if sys.platform == 'linux' else b''
        scope = root / os.fsdecode(b'line\n-escape\x1b' + trailing_byte)
        target = 'app\nnext'
        (scope / '.ycxx' / 'out' / target).mkdir(parents=True)
        (scope / 'build.ycxx').write_text('cpp.executable ' + json.dumps(target) + ' { sources = ["main.cpp"] }\n')
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        escaped_target = r'app\u{a}next'
        escaped_scope = root / (r'line\u{a}-escape\u{1b}' + (r'\xff' if trailing_byte else ''))
        path = escaped_scope / '.ycxx' / 'out' / escaped_target
        expected = (f"ycxx build: error: cannot publish target '{escaped_target}': the executable destination '{path}' is a directory\n"
                    "help: move the directory out of the executable destination, then run the build again\n")
        env = env_for(runtime)
        try:
            plain = subprocess.run([ycxx, 'build', target], cwd=scope, env=env, capture_output=True, timeout=30)
            assert plain.returncode == 1 and not plain.stdout and plain.stderr.startswith(expected.encode()), plain

            traced = subprocess.run([ycxx, 'build', target, '--trace-engine=json'], cwd=scope, env=env,
                                    capture_output=True, timeout=30)
            assert traced.returncode == 1 and not traced.stdout, traced
            lines = traced.stderr.splitlines()
            # Trace records from other producers can still carry raw path bytes. Verify strict
            # UTF-8 on the publication event and the client summary asserted by this fixture.
            [event_line] = [line for line in lines
                            if json.loads(line.decode(errors='surrogateescape')).get('kind') == 'ProjectPublication']
            event = json.loads(event_line.decode())
            assert event['key'] == escaped_target and event['error_here'] and event['errors'] == expected, event
            assert json.loads(lines[-1].decode())['diagnostics'] == [expected], traced
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_manifest_field_diagnostic(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-manifest-field-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        manifest = scope / 'build.ycxx'
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        text = 'cpp.executable "app" {\n    soruces = ["main.cpp"]\n}\n'
        manifest.write_text(text)
        env = env_for(runtime)
        expected = ('build.ycxx:2:5: error: unknown field \'soruces\' for cpp.executable\n'
                    '  2 |     soruces = ["main.cpp"]\n'
                    '    |     ^~~~~~~\n'
                    "help: did you mean 'sources'?\n")
        try:
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 1 and result.stderr.startswith(expected), result.stderr
            assert result.stderr.removeprefix(expected).startswith('Build failed · app ('), result.stderr
            # The bundled rule first has to resolve the field schema. The preview reuses that result.
            preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
            assert preview.returncode == 1 and not preview.stdout and preview.stderr == expected, preview
            summary, events = traced_build(ycxx, scope, env, 'unknown manifest field', succeeds=False)
            assert expected in summary['diagnostics'], summary
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert event['errors'] == expected, event
            assert event['span'] == {'file': 'build.ycxx', 'line': 2, 'column': 5,
                                     'end_line': 2, 'end_column': 12}, event

            for options in ((), ('--tree',), ('--format=html',)):
                shown = run_client(ycxx, scope, env, 'show', 'app', *options)
                assert shown.returncode == 1 and not shown.stdout and shown.stderr == expected, shown
            shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
            assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': expected}, shown

            colored = dict(env, TERM='xterm-256color', NO_COLOR='')
            status, output, report = terminal_build(ycxx, scope, colored)
            assert status == 1 and not output, (status, output, report)
            assert b'\x1b[1;31m^~~~~~~\x1b[0m' in report and b'\x1b[1;32mhelp\x1b[0m' in report, report
            status, output, report = terminal_command(ycxx, scope, colored, 'show', 'app')
            assert status == 1 and not output, (status, output, report)
            assert all(style in report for style in (b'\x1b[1;31merror\x1b[0m', b'\x1b[1;31m^~~~~~~\x1b[0m',
                                                      b'\x1b[1;32mhelp\x1b[0m')), report
            assert '\n'.join(plain_lines(report.decode().splitlines())) + '\n' == expected, report

            trace = Tui(str(ycxx), scope, colored, size=(40, 270),
                        command=['build', 'app', '--trace-engine=interactive'])

            def selected_manifest_field(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]
                return ('ProjectPlan' in rows and ' '.join(expected.split()) in ' '.join(' '.join(rows).split())
                        and any('\x1b[1;31m' in row and "unknown field 'soruces'" in row for row in pane)
                        and any('\x1b[1;31m' in row and '^~~~~~~' in row for row in pane)
                        and any('\x1b[1;32m' in row and "did you mean 'sources'?" in row for row in pane))

            try:
                assert trace.read_until(lambda out: any('ProjectPlan' in row and 'soruces' in row.partition('│')[0]
                                                        for row in plain_lines(Tui.frame_of(out))), timeout=15)
                trace.send(b'x')
                assert trace.read_until(selected_manifest_field, timeout=15), plain_lines(trace.last_frame())
            finally:
                trace.send(b'q')
                status, cooked = trace.wait()
                os.close(trace.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            def check_selected_without_suggestion(report):
                heading, excerpt, marker = [line.strip() for line in report.splitlines()]
                trace = Tui(str(ycxx), scope, colored, size=(40, 340),
                            command=['build', 'app', '--trace-engine=interactive'])

                def selected(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    rows = [row.strip() for row in plain_lines(pane)]
                    return ('ProjectPlan' in rows and not any(row.startswith('help:') for row in rows)
                            and any(rows[i:i + 3] == [heading, excerpt, marker]
                                    and '\x1b[1;31m' in pane[i] and '\x1b[1;31m' in pane[i + 2]
                                    for i in range(len(rows) - 2)))

                try:
                    assert trace.read_until(lambda out: any('ProjectPlan' in row.partition('│')[0]
                                                             for row in plain_lines(Tui.frame_of(out))), timeout=15)
                    trace.send(b'x')
                    assert trace.read_until(selected, timeout=15), plain_lines(trace.last_frame())
                finally:
                    trace.send(b'q')
                    status, cooked = trace.wait()
                    os.close(trace.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            manifest.write_text(text.replace('}\n', '    sources = ["main.cpp"]\n}\n'))
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 1 and result.stderr.startswith(
                expected.removesuffix("help: did you mean 'sources'?\n") + 'Build failed · app ('
            ), result.stderr
            status, output, styled = terminal_build(ycxx, scope, colored)
            assert status == 1 and not output and b'\x1b[1;31m^~~~~~~\x1b[0m' in styled, styled
            assert b'\x1b[1;32mhelp\x1b[0m' not in styled, styled
            assert '\n'.join(plain_lines(styled.decode().splitlines())).startswith(
                expected.removesuffix("help: did you mean 'sources'?\n") + 'Build failed · app ('), styled
            suppressed = expected.removesuffix("help: did you mean 'sources'?\n")
            summary, events = traced_build(ycxx, scope, env, 'already specified replacement field', succeeds=False)
            [planned] = [item for item in events if item.get('kind') == 'ProjectPlan']
            assert planned['errors'] == suppressed and summary['diagnostics'] == [suppressed], (planned, summary)
            check_selected_without_suggestion(suppressed)
            for spelling, printable, visible in (
                (rb'bad\nkey', r'bad\u{a}key', r'"bad\nkey"'),
                ('bad\u202ekey'.encode(), r'bad\u{202e}key', r'"bad\u{202e}key"'),
            ):
                manifest.write_bytes(b'cpp.executable "app" {\n    "' + spelling + b'" = []\n}\n')
                summary, events = traced_build(ycxx, scope, env, 'escaped unknown field in manifest', succeeds=False)
                [field] = [item for item in events if item.get('kind') == 'ProjectPlan']
                [report] = summary['diagnostics']
                assert field['errors'] == report and report.startswith(
                    f"build.ycxx:2:5: error: unknown field '{printable}' for cpp.executable\n"), report
                caret = '^' + '~' * (len(visible) - 1)
                assert report.splitlines()[1:] == [f'  2 |     {visible} = []', f'    |     {caret}'], report
                assert field['span'] == {'file': 'build.ycxx', 'line': 2, 'column': 5,
                                         'end_line': 2, 'end_column': 5 + len(spelling) + 2}, field
                shown = run_client(ycxx, scope, env, 'show', 'app')
                assert shown.returncode == 1 and not shown.stdout and shown.stderr == report, shown
                shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
                assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': report}, shown
                status, output, styled = terminal_command(ycxx, scope, colored, 'show', 'app')
                assert status == 1 and not output and b'\x1b[1;31merror\x1b[0m' in styled, styled
                assert '\n'.join(plain_lines(styled.decode().splitlines())) + '\n' == report, styled
                check_selected_without_suggestion(report)
            manifest.write_text(text.replace('soruces', 'sources'))
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 0 and result.stderr.startswith('Built app ('), result.stderr
            shown = run_client(ycxx, scope, env, 'show', 'app', '--tree')
            assert shown.returncode == 0 and shown.stdout and not shown.stderr, shown
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_invalid_manifest_field_encoding(ycxx):
    with (tempfile.TemporaryDirectory(prefix='ycxx-manifest-field-encoding-') as workspace,
          tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime):
        scope = Path(workspace).resolve()
        manifest = scope / 'build.ycxx'
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        env = env_for(runtime)
        colored = dict(env, TERM='xterm-256color', NO_COLOR='')
        try:
            for source, key in ((b'    "bad\\n\xff" = []', r'bad\u{a}\xff'),
                                (b'    sources = [[{ "nested\xff" = [] }]]', r'nested\xff')):
                manifest.write_bytes(b'cpp.executable "app" {\n' + source + b'\n}\n')
                column = source.index(b'\xff') + 1
                headline = f"build.ycxx:2:{column}: error: rule field name '{key}' contains invalid UTF-8"
                repair = 'save the manifest as UTF-8 or replace the invalid byte in this field name'
                excerpt = source.replace(b'\xff', b'?').decode()
                expected = f'{headline}\n  2 | {excerpt}\n    | {" " * (column - 1)}^\nhelp: {repair}\n'

                shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
                assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': expected}, shown
                summary, events = traced_build(ycxx, scope, env, 'invalid rule field encoding', succeeds=False)
                [plan] = [event for event in events if event.get('kind') == 'ProjectPlan']
                assert plan['outcome'] == 'failed' and plan['errors'] == expected and summary['diagnostics'] == [expected], (plan, summary)
                assert plan['span'] == {'file': 'build.ycxx', 'line': 2, 'column': column,
                                        'end_line': 2, 'end_column': column + 1}, plan
                assert not any(event.get('kind') == 'RuleWorker' for event in events), events

                for command in ('build', 'show'):
                    status, output, report = terminal_command(ycxx, scope, colored, command, 'app')
                    assert status == 1 and not output, (status, output, report)
                    assert all(mark in report for mark in (b'\x1b[1;31merror\x1b[0m', b'\x1b[1;31m^\x1b[0m',
                                                           b'\x1b[1;32mhelp\x1b[0m')), report
                    visible = plain_lines(report.decode().splitlines())
                    first = next(row for row in visible if ': error: ' in row or ': warning: ' in row)
                    assert first == headline and expected.rstrip() in '\n'.join(visible), report

                trace = Tui(str(ycxx), scope, colored, size=(40, 275),
                            command=['build', 'app', '--trace-engine=interactive'])

                def selected_encoding_error(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    rows = [row.strip() for row in plain_lines(pane)]
                    source_row, marker_row = [row.strip() for row in expected.splitlines()[1:3]]
                    return ('ProjectPlan' in rows and ' '.join(expected.split()) in ' '.join(' '.join(rows).split())
                            and any('\x1b[1;31m' in row and 'contains invalid UTF-8' in row for row in pane)
                            and any(visible == source_row and marker == marker_row
                                    and '\x1b[1;31m' in styled and '^\x1b[0m' in styled
                                    for visible, marker, styled in zip(rows, rows[1:], pane[1:]))
                            and any('\x1b[1;32m' in row and repair in row for row in pane))

                try:
                    assert trace.read_until(lambda out: any('ProjectPlan(app) failed' in row
                                                            for row in plain_lines(Tui.frame_of(out))), timeout=15)
                    trace.send(b'x')
                    assert trace.read_until(selected_encoding_error, timeout=15), plain_lines(trace.last_frame())
                finally:
                    trace.send(b'q')
                    status, cooked = trace.wait()
                    os.close(trace.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            valid = b'cpp.executable "app" {\n    sources = ["main.cpp"]\n}\n'
            unused = b'cpp.library "unused" { "bad\xff" = [] }\n'
            manifest.write_bytes(valid + unused)
            column = unused.index(b'\xff') + 1
            encoding_error = (f'build.ycxx:4:{column}: error: invalid UTF-8 in build definition\n'
                              '  4 | cpp.library "unused" { "bad?" = [] }\n'
                              f'    | {" " * (column - 1)}^\n'
                              'help: save build.ycxx as UTF-8 before exporting the project inspection\n')
            for format_ in ('json', 'html'):
                shown = run_client(ycxx, scope, env, 'show', 'app', f'--format={format_}')
                assert shown.returncode == 1 and not shown.stdout, shown
                error = json.loads(shown.stderr)['error'] if format_ == 'json' else shown.stderr
                assert error == encoding_error, shown
            raw = subprocess.run([ycxx, 'show', 'app', '--format=source'], cwd=scope, env=env,
                                 capture_output=True, timeout=20)
            assert raw.returncode == 0 and raw.stdout == valid + unused and not raw.stderr, raw
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 0 and result.stderr.startswith('Built app ('), result.stderr
            manifest.write_bytes(valid)
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 0, result.stderr
            repaired = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
            assert repaired.returncode == 0 and json.loads(repaired.stdout)['definition'] == valid.decode(), repaired
            (scope / 'saved.json').write_text(repaired.stdout, encoding='utf-8')
            manifest.write_bytes(valid + unused)
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 0, result.stderr
            compared = run_client(ycxx, scope, env, 'show', 'app', '--format=json', '--against', 'saved.json')
            assert compared.returncode == 0 and json.loads(compared.stdout)['changes'] == [], compared
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_manifest_syntax_diagnostic(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-manifest-syntax-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        manifest = scope / 'build.ycxx'
        manifest.write_text('cpp.executable "app" {\n    sources = ["main.cpp"]\n'
                            '    sources = ["aux.cpp"]\n}\n')
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        expected = ("build.ycxx:3:5: error: duplicate field 'sources'\n"
                    '  3 |     sources = ["aux.cpp"]\n'
                    '    |     ^~~~~~~\n'
                    'build.ycxx:2:5: note: first assignment of this field\n'
                    '  2 |     sources = ["main.cpp"]\n'
                    '    |     ^~~~~~~\n'
                    'help: keep one assignment for this field and combine the values if needed\n')
        terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
        colors = {'error': '31', 'note': '36', 'help': '32'}

        def check_ansi(diagnostic, *args):
            status, stdout, colored = terminal_command(ycxx, scope, terminal_env, *args)
            assert status == 1 and not stdout, (status, stdout, colored)
            assert all(f'\x1b[1;{color}m{name}'.encode() in colored
                       for name, color in colors.items() if f'{name}:' in diagnostic), colored
            return '\n'.join(plain_lines(colored.decode().splitlines())) + '\n'

        def check_views(diagnostic):
            preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
            assert preview.returncode == 1 and not preview.stdout and preview.stderr == diagnostic, preview
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 1 and not result.stdout, result
            assert result.stderr.startswith(diagnostic + 'Build failed · app ('), result.stderr
            for target in ('app', '--targets'):
                text = run_client(ycxx, scope, env, 'show', target)
                assert text.returncode == 1 and not text.stdout and text.stderr == diagnostic, text
                encoded = run_client(ycxx, scope, env, 'show', target, '--format=json')
                assert encoded.returncode == 1 and not encoded.stdout, encoded
                assert json.loads(encoded.stderr) == {'error': diagnostic}, encoded
                assert check_ansi(diagnostic, 'show', target) == diagnostic

        def check_syntax_surfaces(label, diagnostic, span):
            labels = [name for name in colors if f'{name}:' in diagnostic]
            assert check_ansi(diagnostic, 'build', 'app').startswith(diagnostic + 'Build failed · app (')

            summary, events = traced_build(ycxx, scope, env, label, succeeds=False)
            [plan] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert plan['outcome'] == 'failed' and plan['error_here'] and plan['span'] == span, plan
            assert plan['errors'] == diagnostic and summary['diagnostics'] == [diagnostic], (plan, summary)

            terminal = Tui(str(ycxx), scope, terminal_env, size=(42, 200),
                           command=['build', 'app', '--trace-engine=interactive'])

            def shows_project_plan_report(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.removeprefix(' ').rstrip() for row in plain_lines(pane)]
                report, help_label, help_text = diagnostic.partition('help: ')
                _, found, tail = ('\n'.join(rows) + '\n').partition(report)
                # The pane may wrap help on a narrow screen. Match the excerpts and underlines exactly.
                help_matches = not help_label or ' '.join(tail.split()).startswith(help_label + help_text.rstrip())
                return ('ProjectPlan' in rows and found and help_matches
                        and all(any(f'\x1b[1;{colors[name]}m' in row and f'{name}:' in row
                                    for row in pane) for name in labels))

            try:
                assert terminal.read_until(lambda out: b'ycxx trace' in out, timeout=15)
                terminal.send(b'x')
                assert terminal.read_until(shows_project_plan_report, timeout=15), plain_lines(terminal.last_frame())
            finally:
                terminal.send(b'q')
                status, cooked = terminal.wait()
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        try:
            check_views(expected)
            summary, events = traced_build(ycxx, scope, env, 'duplicate manifest field', succeeds=False)
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert summary['diagnostics'] == [expected] and event['errors'] == expected, (summary, event)
            assert event['outcome'] == 'failed' and event['span'] == {
                'file': 'build.ycxx', 'line': 3, 'column': 5, 'end_line': 3, 'end_column': 12}, event

            terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(42, 200),
                           command=['build', 'app', '--trace-engine=interactive'])

            def displays_notes(out):
                frame = Tui.frame_of(out)
                return (any('\x1b[1;31m' in line and 'duplicate field' in line for line in frame)
                        and any('\x1b[1;36m' in line and 'first assignment' in line for line in frame)
                        and any('\x1b[1;32m' in line and 'keep one assignment' in line for line in frame))

            try:
                assert terminal.read_until(lambda out: b'ycxx trace' in out, timeout=15)
                terminal.send(b'x')
                assert terminal.read_until(displays_notes, timeout=15), plain_lines(terminal.last_frame())
            finally:
                terminal.send(b'q')
                status, cooked = terminal.wait()
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            manifest.write_bytes(b'\r \n@\n')
            expected_point = 'build.ycxx:3:1: error: expected a name\n  3 | @\n    | ^\n'
            check_views(expected_point)
            check_syntax_surfaces('bad name', expected_point, {
                'file': 'build.ycxx', 'line': 3, 'column': 1, 'end_line': 3, 'end_column': 1})

            for ending in (b'\n', b'\r\n'):
                manifest.write_bytes(b'a "oops' + ending)
                line_break = ('build.ycxx:1:8: error: line break inside a quoted string\n'
                              '  1 | a "oops\n'
                              '    |        ^ …\n'
                              'build.ycxx:1:3: note: this string starts here\n'
                              '  1 | a "oops\n'
                              '    |   ^\n'
                              r'help: close the string before the line break or use \n or \r to write it as an escape'
                              '\n')
                check_views(line_break)
                check_syntax_surfaces('line break inside a quoted name', line_break, {
                    'file': 'build.ycxx', 'line': 1, 'column': 8, 'end_line': 2, 'end_column': 1})

            for byte, message, excerpt, underline, help_text in (
                (b'\t', 'tab inside a quoted string', 'a "a    b" {}', '^~~~',
                 r'use \t for a tab in the string'),
                (b'\x01', 'control character 0x01 inside a quoted string', r'a "a\u{1}b" {}', '^~~~~',
                 'remove this character or replace it with the intended text'),
            ):
                manifest.write_bytes(b'a "a' + byte + b'b" {}\n')
                control = (f'build.ycxx:1:5: error: {message}\n'
                           f'  1 | {excerpt}\n'
                           f'    |     {underline}\n'
                           'build.ycxx:1:3: note: this string starts here\n'
                           f'  1 | {excerpt}\n'
                           '    |   ^\n'
                           f'help: {help_text}\n')
                check_views(control)
                check_syntax_surfaces(message, control, {
                    'file': 'build.ycxx', 'line': 1, 'column': 5, 'end_line': 1, 'end_column': 6})

            manifest.write_text('cpp.executable "app" {\n    sources ["main.cpp"]\n}\n')
            assignment = ('build.ycxx:2:13: error: expected \'=\' after field "sources"\n'
                          '  2 |     sources ["main.cpp"]\n'
                          '    |             ^\n'
                          "help: insert '= ' at build.ycxx:2:13\n")
            check_views(assignment)
            check_syntax_surfaces('missing assignment delimiter', assignment, {
                'file': 'build.ycxx', 'line': 2, 'column': 13, 'end_line': 2, 'end_column': 14})

            manifest.write_text('cpp.executable "app" {\n    sources 💥\n}\n', encoding='utf-8')
            summary, events = traced_build(ycxx, scope, env, 'unexpected scalar', succeeds=False)
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert event['span'] == {'file': 'build.ycxx', 'line': 2, 'column': 13,
                                     'end_line': 2, 'end_column': 17}, event
            assert "expected '='" in summary['diagnostics'][0], summary

            manifest.write_bytes(b'a "p" { "\xff" = [] "\xff" = [] }\n')
            summary, events = traced_build(ycxx, scope, env, 'invalid bytes in repeated key', succeeds=False)
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert "duplicate field '\\xff'" in event['errors'] and summary['diagnostics'] == [event['errors']], events

            manifest.write_text('cpp.executable "app" {\n    sources = ["main.cpp"]\n}\n')
            traced_build(ycxx, scope, env, 'manifest syntax repaired')
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_missing_project_targets(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-missing-target-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        manifest = scope / 'build.ycxx'
        app = 'cpp.executable "app" {\n    sources = ["main.cpp"]\n}\n'
        manifest.write_text(app)
        (scope / 'main.cpp').write_text('int main() { return 0; }\n')
        (scope / 'core.cpp').write_text('int core() { return 0; }\n')

        def check_inspection_and_preview(target, diagnostic):
            for options in ((), ('--tree',)):
                shown = run_client(ycxx, scope, env, 'show', target, *options)
                assert shown.returncode == 1 and not shown.stdout and shown.stderr == diagnostic, shown
            shown = run_client(ycxx, scope, env, 'show', target, '--format=json')
            assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': diagnostic}, shown
            preview = run_client(ycxx, scope, env, 'build', target, '--dry-run')
            assert preview.returncode == 1 and not preview.stdout and preview.stderr == diagnostic, preview

        def check_target_terminal(target, diagnostic, related=True):
            terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''),
                           command=['build', target])
            try:
                status, cooked = terminal.wait()
            finally:
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
            styled = terminal.out
            if related:
                assert all(code in styled for code in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), styled
            else:
                assert b'\x1b[1;31merror' in styled and b'\x1b[1;32mhelp' in styled, styled
                assert b'\x1b[1;36mnote' not in styled, styled
            plain = '\n'.join(plain_lines(styled.decode().splitlines()))
            assert diagnostic.rstrip() in plain, plain

        def check_target_trace(target, diagnostic, underline=None, related=True):
            terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(43, 255),
                           command=['build', target, '--trace-engine=interactive'])

            def shows_target_failure(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                plain = ' '.join(' '.join(plain_lines(pane)).split())
                return (' '.join(diagnostic.split()) in plain
                        and any('\x1b[1;31m' in row and 'unknown target' in row for row in pane)
                        and any('\x1b[1;32m' in row and 'help' in row for row in pane)
                        and (underline is None or any('\x1b[1;31m' in row and underline in row for row in pane))
                        and any('\x1b[1;36m' in row and 'this target is declared here' in row
                                for row in pane) == related)

            try:
                assert terminal.read_until(lambda out: b'ycxx trace' in out, timeout=15), plain_lines(terminal.last_frame())
                terminal.send(b'x')
                assert terminal.read_until(shows_target_failure, timeout=15), plain_lines(terminal.last_frame())
            finally:
                terminal.send(b'q')
                status, cooked = terminal.wait()
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        try:
            missing = run_client(ycxx, scope, env, 'build', 'appp', '--trace-engine=json')
            assert missing.returncode == 1 and not missing.stdout, missing
            events = [json.loads(line) for line in missing.stderr.splitlines()]
            [plan] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert plan['outcome'] == 'failed' and 'span' not in plan, plan
            reported = plan['errors']
            assert events[-1]['diagnostics'] == [reported], events
            assert reported.startswith("ycxx: error: unknown target 'appp'\n"), reported
            assert 'build.ycxx:1:16: note: this target is declared here' in reported, reported
            assert "help: did you mean 'app'? Run 'ycxx show --targets' to list the declared targets\n" in reported
            built = run_client(ycxx, scope, env, 'build', 'appp')
            assert built.returncode == 1 and not built.stdout and built.stderr.startswith(reported + 'Build failed'), built
            check_inspection_and_preview('appp', reported)
            check_target_terminal('appp', reported)
            check_target_trace('appp', reported)
            raw = subprocess.run([os.fsencode(ycxx), b'build', b'bad-\xff', b'--trace-engine=json'],
                                 cwd=scope, env=env, capture_output=True, timeout=30)
            assert raw.returncode == 1 and not raw.stdout, raw
            records = [json.loads(line) for line in raw.stderr.splitlines()]
            [raw_plan] = [event for event in records if event.get('kind') == 'ProjectPlan']
            assert raw_plan['key'] == r'bad-\xff' and r"unknown target 'bad-\xff'" in raw_plan['errors'], raw_plan

            manifest.write_text(app + 'cpp.executable "appe" {}\n')
            preview = run_client(ycxx, scope, env, 'build', 'appp', '--dry-run')
            assert preview.returncode == 1 and not preview.stdout, preview
            assert preview.stderr == ("ycxx: error: unknown target 'appp'\n"
                                      "help: Run 'ycxx show --targets' to list the declared targets\n"), preview

            manifest.write_text(app.replace('}\n', '    deps = ["apq"]\n}\n'))
            summary, _ = traced_build(ycxx, scope, env, 'non-library dependency suggestion', succeeds=False)
            [reported] = summary['diagnostics']
            assert reported.endswith('help: refer to a declared library or add a library declaration for this dependency\n')
            assert 'note:' not in reported and 'did you mean' not in reported, reported
            check_target_terminal('app', reported, related=False)
            check_target_trace('app', reported, '^~~~~', related=False)

            manifest.write_text(app.replace('}\n', '    deps = ["libary"]\n}\n')
                                + 'cpp.library\n    "library" {\n    sources = ["core.cpp"]\n}\n'
                                + 'cpp.executable "libaryx" {}\n')
            summary, events = traced_build(ycxx, scope, env, 'unknown authored dependency', succeeds=False)
            [plan] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert plan['outcome'] == 'failed' and plan['span'] == {
                'file': 'build.ycxx', 'line': 3, 'column': 13, 'end_line': 3, 'end_column': 21}, plan
            reported = plan['errors']
            assert summary['diagnostics'] == [reported], summary
            assert ("build.ycxx:3:13: error: unknown target 'libary'\n"
                    '  3 |     deps = ["libary"]\n'
                    '    |             ^~~~~~~~\n') in reported, reported
            assert ('build.ycxx:6:5: note: this target is declared here\n'
                    '  6 |     "library" {\n'
                    '    |     ^~~~~~~~~\n') in reported, reported
            assert reported.endswith("help: did you mean 'library'?\n"), reported
            cached, events = traced_build(ycxx, scope, env, 'cached authored dependency', succeeds=False)
            assert cached['diagnostics'] == [reported] and not action_keys(events, 'RuleWorker'), (cached, events)
            check_inspection_and_preview('app', reported)
            check_target_terminal('app', reported)

            terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(42, 220),
                           command=['build', 'app', '--trace-engine=interactive'])

            def shows_dependency(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                return (any('\x1b[1;31m' in row and 'unknown target' in row for row in pane)
                        and any('\x1b[1;31m' in row and '^~~~~~~~' in row for row in pane)
                        and any('\x1b[1;36m' in row and 'this target is declared here' in row for row in pane)
                        and any('\x1b[1;32m' in row and "did you mean 'library'?" in row for row in pane))

            try:
                assert terminal.read_until(lambda output: b'ycxx trace' in output, timeout=15), plain_lines(terminal.last_frame())
                terminal.send(b'x')
                assert terminal.read_until(shows_dependency, timeout=15), plain_lines(terminal.last_frame())
            finally:
                terminal.send(b'q')
                status, cooked = terminal.wait()
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
            manifest.write_text(manifest.read_text().replace('deps = ["libary"]', 'deps = ["library"]'))
            traced_build(ycxx, scope, env, 'apply the suggested library name')
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_project_root_kind(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-project-root-kind-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        colored = dict(env, TERM='xterm-256color', NO_COLOR='')
        contents = ('cpp.host_executable "scanner" { sources = ["scanner.cc"] }\n'
                    'cpp.library "core" { sources = ["core.cc"] }\n'
                    'cpp.executable "app" { sources = ["main.cc"] deps = ["core"] }\r'
                    '    missing.rule "unresolved" {}\n')
        manifest = scope / 'build.ycxx'
        manifest.write_text(contents)
        (scope / 'scanner.cc').write_text('int main() { return 0; }\n')
        (scope / 'core.cc').write_text('int core() { return 0; }\n')
        (scope / 'main.cc').write_text('int core();\nint main() { return core(); }\n')
        cases = (
            ('scanner', 1, 'cpp.host_executable', "target 'scanner' is a host executable",
             'use this host executable as a generator input, or select an application target to build',
             'generators-and-host-tools'),
            ('core', 2, 'cpp.library', "target 'core' is a library",
             "build an executable target that lists this library in 'deps'", 'build-a-workspace'),
            ('unresolved', 4, 'missing.rule', "target 'unresolved' uses unrecognized rule 'missing.rule'",
             "check the rule name and import its package in 'build.ycxx'", 'build-a-workspace'),
        )
        try:
            for target, line, kind, cause, help_text, guide in cases:
                source = contents.splitlines()[line - 1]
                column = source.index(kind) + 1
                headline = f"build.ycxx:{line}:{column}: error: {cause} and cannot be built directly"
                caret = '^' + '~' * (len(kind) - 1)
                expected = (f'{headline}\n  {line} | {source}\n    |{" " * column}{caret}\n'
                            f'help: {help_text}\nsee: https://ycxx.org/guides/projects/#{guide}\n')
                for _ in range(2):
                    result = run_client(ycxx, scope, env, 'build', target, '--trace-engine=json')
                    assert result.returncode == 1 and not result.stdout, result
                    events = [json.loads(row) for row in result.stderr.splitlines()]
                    [plan] = [event for event in events if event.get('kind') == 'ProjectPlan']
                    assert (plan['key'], plan['outcome'], plan['errors']) == (target, 'failed', expected), plan
                    assert plan['span'] == {'file': 'build.ycxx', 'line': line, 'column': column,
                                            'end_line': line, 'end_column': column + len(kind)}, plan
                    assert events[-1]['diagnostics'] == [expected], events[-1]
                preview = run_client(ycxx, scope, env, 'build', target, '--dry-run')
                assert preview.returncode == 1 and not preview.stdout and preview.stderr == expected, preview
                status, stdout, ansi = terminal_command(ycxx, scope, colored, 'build', target)
                assert status == 1 and not stdout, (status, stdout, ansi)
                assert ('\x1b[1;31m' + caret + '\x1b[0m').encode() in ansi, ansi
                assert b'\x1b[1;32mhelp\x1b[0m' in ansi, ansi
                assert '\n'.join(plain_lines(ansi.decode().splitlines())).startswith(expected), ansi

                terminal = Tui(str(ycxx), scope, colored, size=(42, 330),
                               command=['build', target, '--trace-engine=interactive'])

                def selected(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    rows = plain_lines(pane)
                    exact_span = any(
                        excerpt.strip() == f'{line} | {source}'
                        and marker.partition('|')[2].rstrip() == ' ' * column + caret
                        and caret + '\x1b[0m' in styled_marker and '\x1b[1;31m' in styled_marker
                        for excerpt, marker, styled_marker in zip(rows, rows[1:], pane[1:]))
                    return ('ProjectPlan' in [row.strip() for row in rows]
                            and any(headline in row and '\x1b[1;31m' in row for row in pane)
                            and exact_span
                            and any(help_text in row and '\x1b[1;32m' in row for row in pane))

                try:
                    assert terminal.read_until(lambda out: any('ProjectPlan' in row.partition('│')[0]
                                               for row in plain_lines(Tui.frame_of(out))), timeout=15)
                    terminal.send(b'x')
                    assert terminal.read_until(selected, timeout=15), plain_lines(terminal.last_frame())
                finally:
                    terminal.send(b'q')
                    status, cooked = terminal.wait()
                    os.close(terminal.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            for target in ('scanner', 'core'):
                result = run_client(ycxx, scope, env, 'show', target, '--format=json')
                assert result.returncode == 0 and json.loads(result.stdout)['target'] == target, result
            shown = run_client(ycxx, scope, env, 'show', 'unresolved', '--format=json')
            assert shown.returncode == 1 and not shown.stdout, shown
            report = json.loads(shown.stderr)['error']
            assert "target 'unresolved' uses unrecognized rule 'missing.rule' and cannot be inspected directly" in report, report
            assert "help: check the rule name and import its package in 'build.ycxx'" in report, report
            app = run_client(ycxx, scope, env, 'build', 'app')
            assert app.returncode == 0 and (scope / '.ycxx/out/app').is_file(), app
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_cached_link_diagnostic(ycxx):
    triple = 'arm64-apple-darwin'
    args = [f'--target={triple}']
    with tempfile.TemporaryDirectory(prefix='ycxx-project-link-report-') as workspace, \
            tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        (scope / 'build.ycxx').write_text('cpp.executable "app" { sources = ["main.cpp", "other.cpp"] }\n')
        (scope / 'main.cpp').write_text('int alpha() { return 1; }\nint beta() { return 2; }\n'
                                        'int main() { return alpha() + beta(); }\n')
        other = scope / 'other.cpp'
        other.write_text('int alpha() { return 3; }\nint beta() { return 4; }\n')
        try:
            fresh, events = traced_build(ycxx, scope, env, 'first native link fails', *args, succeeds=False)
            [link] = [event for event in events if event.get('error_here')]
            assert link['kind'] == 'Link' and link['outcome'] == 'executed', link
            first, second = fresh['diagnostics']
            assert first.startswith("duplicate symbol 'alpha()'") and second.startswith("duplicate symbol 'beta()'"), fresh
            report = f'ycxx: error: {first}\nycxx: error: {second}\n'
            assert link['errors'] == report, link

            terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
            styled = [f'ycxx: \x1b[1;31merror\x1b[0m: {message}'.encode() for message in (first, second)]
            status, stdout, stderr = terminal_build(ycxx, scope, terminal_env, *args)
            assert status == 1 and not stdout, (status, stdout, stderr)
            assert [row for row in stderr.splitlines() if row in styled] == styled, stderr

            reused, events = traced_build(ycxx, scope, env, 'unchanged native link stays failed', *args, succeeds=False)
            [workspace_event] = [event for event in events if event.get('error_here')]
            assert workspace_event['kind'] == 'WorkspaceBuild' and workspace_event['outcome'] == 'reused', workspace_event
            assert workspace_event['errors'] == report and reused['diagnostics'] == fresh['diagnostics'], reused
            assert not any(event.get('kind') == 'Link' for event in events), events

            lines = report.splitlines()
            streamed = run_client(ycxx, scope, env, 'build', 'app', '--trace-engine=stream', *args)
            assert streamed.returncode == 1 and not streamed.stdout, streamed
            trace_lines = streamed.stderr.splitlines()
            [origin] = [i for i, row in enumerate(trace_lines)
                        if 'WorkspaceBuild(' in row and ' reused ' in row and row.endswith('← error here')]
            assert [row.lstrip() for row in trace_lines[origin + 1:origin + 1 + len(lines)]] == lines, streamed

            columns = max(340, 3 * (max(map(len, lines)) + 4))
            browser = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(42, columns),
                          command=['build', 'app', '--trace-engine=interactive', *args])

            def reused_report_is_visible(out, kind='WorkspaceBuild'):
                pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
                return (kind in [row.strip() for row in plain_lines(pane)]
                        and all(any(f'\x1b[1;31m{line}\x1b[0m' in row for row in pane) for line in lines))

            try:
                assert browser.read_until(lambda out: b'ycxx trace' in out and out.endswith(b'\x1b[?25l'), timeout=15)
                browser.send(b'x')
                assert browser.read_until(reused_report_is_visible, timeout=15), plain_lines(browser.last_frame())
            finally:
                browser.send(b'q')
                status, cooked = browser.wait()
                os.close(browser.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
            _, restored, final_report = browser.out.rpartition(b'\x1b[?1049l')
            assert restored and [row for row in final_report.splitlines() if row in styled] == styled, final_report

            watch = Tui(str(ycxx), scope, terminal_env, size=(42, columns),
                        command=['build', 'app', '--watch', '--trace-engine=interactive', *args])

            def request_finished(out):
                return out.endswith(b'\x1b[?25l') and any(
                    'request(build 1)' in row and (') executed' in row or ') reused' in row)
                    for row in plain_lines(Tui.frame_of(out)))

            try:
                assert watch.read_until(request_finished, timeout=15), plain_lines(watch.last_frame())
                watch.send(b'g')
                assert watch.read_until(lambda out: reused_report_is_visible(out, 'request'), timeout=15), \
                    plain_lines(watch.last_frame())
            finally:
                watch.send(b'q')
                status, cooked = watch.wait()
                os.close(watch.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)

            other.write_text('int alpha() { return 6; }\nint beta() { return 7; }\n')
            status, stdout, stderr = terminal_build(ycxx, scope, terminal_env, *args)
            assert status == 1 and not stdout, (status, stdout, stderr)
            assert [row for row in stderr.splitlines() if row in styled] == styled, stderr

            other.write_text('int unrelated() { return 5; }\n')
            output = f'.ycxx/targets/{triple}/out/app'
            repaired, events = traced_build(ycxx, scope, env, 'repair the duplicate definitions', *args, output=output)
            assert not repaired['diagnostics'] and not any(event.get('error_here') for event in events), repaired
            assert (scope / output).is_file(), repaired
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def check_source_checks_and_policies(ycxx):
    with tempfile.TemporaryDirectory(prefix='ycxx-project-checks-') as workspace, \
         tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        scope = Path(workspace).resolve()
        env = env_for(runtime)
        root = Path(__file__).resolve().parents[2]
        headers = scope / 'include' / 'ycxx'
        headers.mkdir(parents=True)
        shutil.copyfile(root / 'packages/ycxx-policies/include/ycxx/ownership.hpp', headers / 'ownership.hpp')
        shutil.copyfile(root / 'examples/affine/permit.hpp', scope / 'permit.hpp')
        body = '''\
#include "permit.hpp"
namespace device { int poll() { return 0; } }
int use_permit(bool early) {
    using namespace ycxx_affine;
    while (early) { device::poll(); break; }
    auto p = issue();
    if (early) redeem(static_cast<Permit&&>(p));
    redeem(static_cast<Permit&&>(p));
    return 0;
}
'''
        (scope / 'core.cc').write_text(body)
        (scope / 'idle.cc').write_text('int unused() { return 0; }\n')
        (scope / 'main.cc').write_text('''\
namespace device { int poll(); }
int use_permit(bool);
int main() { return device::poll() + use_permit(false); }
''')
        manifest = scope / 'build.ycxx'
        catalog = scope / 'checks.json'
        catalog_data = {
            'schemaVersion': 1,
            'catalog': 'project',
            'rules': [
                {
                    'id': 'poll-in-loop',
                    'title': 'Keep poll outside loops',
                    'message': 'Move poll outside the loop.',
                    'check': {'kind': 'match', 'query': {'all': [
                        {'callee': 'device::poll'}, {'ancestor': {'kind': 'while'}},
                    ]}},
                },
                {
                    'id': 'manual-rule',
                    'title': 'Review devices',
                    'coverageNote': 'Requires a source review.',
                    'check': {'kind': 'unavailable', 'reason': 'manual-review'},
                },
                {
                    'id': 'unsupported-rule',
                    'title': 'Check remote calls',
                    'coverageNote': 'Requires interprocedural analysis.',
                    'check': {'kind': 'unavailable', 'reason': 'unsupported'},
                },
            ],
        }

        def configure(level, policies, rule='poll-in-loop'):
            manifest.write_text(f'''\
cpp.library "core" {{
    sources = ["core.cc", "idle.cc"]
    public_include_dirs = ["include"]
    check_catalogs = ["checks.json"]
    checks = {{ "project/{rule}" = "{level}" }}
    policies = "{policies}"
}}
cpp.executable "app" {{
    sources = ["main.cc"]
    deps = ["core"]
    policies = "off"
}}
''')

        def build(label, succeeds=True):
            report, _ = traced_build(ycxx, scope, env, label, succeeds=succeeds)
            return '\n'.join(report['diagnostics'])

        def check_configuration(label, written, cause, help_text, catalog_reason=None):
            line, source = next((line, source) for line, source in enumerate(manifest.read_text().splitlines(), 1)
                                if written in source)
            column = source.index(written) + 1
            summary, events = traced_build(ycxx, scope, env, label, succeeds=False)
            [report] = summary['diagnostics']
            [plan] = [event for event in events if event.get('kind') == 'ProjectPlan' and event.get('error_here')]
            assert plan['outcome'] == 'failed' and plan['errors'] == report, plan
            assert plan['span'] == {'file': 'build.ycxx', 'line': line, 'column': column,
                                    'end_line': line, 'end_column': column + len(written)}, plan
            assert report.startswith(f'build.ycxx:{line}:{column}: error: {cause}\n'), report
            assert f'help: {help_text}\n' in report and '#run-source-checks-and-policies' in report, report
            if catalog_reason:
                token = f'"{catalog_reason}"'
                row, excerpt = next((row, text) for row, text in enumerate(catalog.read_text().splitlines(), 1)
                                    if f'"reason": {token}' in text)
                start = excerpt.index(token)
                note_caret = '^' + '~' * (len(token) - 1)
                note = (f"checks.json:{row}:{start + 1}: note: the catalog marks this rule '{catalog_reason}'\n"
                        f'  {row} | {excerpt}\n'
                        f'  {" " * len(str(row))} | {" " * start}{note_caret}\n')
                assert note in report, report
            shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
            assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': report}, shown

            colored = dict(env, TERM='xterm-256color', NO_COLOR='')
            status, stdout, styled = terminal_build(ycxx, scope, colored)
            assert status == 1 and not stdout, (status, stdout, styled)
            caret = b'^' + b'~' * (len(written) - 1)
            assert b'\x1b[1;31merror\x1b[0m' in styled and b'\x1b[1;31m' + caret + b'\x1b[0m' in styled, styled
            assert b'\x1b[1;32mhelp\x1b[0m' in styled, styled
            assert ('\n'.join(plain_lines(styled.decode().splitlines())) + '\n').startswith(report), styled
            if catalog_reason:
                assert b'\x1b[1;36mnote\x1b[0m' in styled, styled
                assert b'\x1b[1;36m' + note_caret.encode() + b'\x1b[0m' in styled, styled

            return report

        def check_selected_configuration(cause, help_text, report):
            view = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(39, 325),
                       command=['build', 'app', '--trace-engine=interactive'])

            def selected(out):
                pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
                text = ' '.join(' '.join(plain_lines(pane)).split())
                return (' '.join(report.split()) in text
                        and any('\x1b[1;31m' in row and cause in row for row in pane)
                        and any('\x1b[1;36m' in row and 'manual-review' in row for row in pane)
                        and any('\x1b[1;32m' in row and help_text in row for row in pane))

            try:
                assert view.read_until(lambda out: any('ProjectPlan(app)' in row and cause in row
                                                       for row in plain_lines(Tui.frame_of(out))), timeout=15)
                view.send(b'x')
                assert view.read_until(selected, timeout=15), plain_lines(view.last_frame())
            finally:
                view.send(b'q')
                status, cooked = view.wait()
                os.close(view.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        executable = scope / '.ycxx/out/app'
        spent = "affine resource 'p' may already have been consumed"
        poll = 'Move poll outside the loop. [project/poll-in-loop]'
        catalog.write_text(json.dumps(catalog_data))
        try:
            configure('off', 'off')
            assert not build('checks disabled')
            original = executable.read_bytes()

            configure('warning', 'warning')
            warnings = build('advisory catalog and policies')
            assert f'core.cc:5:21: warning: {poll}' in warnings, warnings
            assert f'warning: {spent}' in warnings, warnings
            assert warnings.count(poll) == 1 and 'main.cc:' not in warnings, warnings
            assert build('cached advisory diagnostics') == warnings
            check_program(executable, 0)
            (scope / 'core.cc').write_text('\n' + body)
            moved, events = traced_build(ycxx, scope, env, 'moving a checked source range')
            assert any(f'core.cc:6:21: warning: {poll}' in entry for entry in moved['diagnostics']), moved
            rerun = {Path(event['span']['file']).name for event in events if event.get('kind') == 'CheckSourceUnit'
                     and event.get('outcome') in ('executed', 'recomputed')}
            assert rerun == {'core.cc'}, rerun
            (scope / 'core.cc').write_text(body)

            configure('error', 'warning')
            failure = build('catalog blocks publication', succeeds=False)
            assert f'error: {poll}' in failure and f'warning: {spent}' in failure, failure
            assert executable.read_bytes() == original

            configure('off', 'error')
            failure = build('library requires checked policies', succeeds=False)
            assert f'error: {spent}' in failure and poll not in failure, failure
            assert executable.read_bytes() == original
            (scope / 'core.cc').write_text(body.replace('    if (early) redeem(static_cast<Permit&&>(p));\n', ''))
            assert not build('checked build after fixing policy violation')

            configure('error', 'off')
            callee = catalog_data['rules'][0]['check']['query']['all'][0]
            callee['callee'] = 'device::other'
            catalog.write_text(json.dumps(catalog_data))
            assert not build('updated catalog allows build')
            callee['callee'] = 'device::poll'
            catalog.write_text(json.dumps(catalog_data))
            assert poll in build('resident build rereads changed catalog', succeeds=False)
            before_configuration_errors = executable.read_bytes()

            configure('warning', 'off', rule='pol-in-loop')
            check_configuration('misspelled check rule', '"project/pol-in-loop"',
                                "unknown check rule 'project/pol-in-loop'", "did you mean 'project/poll-in-loop'?")
            manifest.write_text(manifest.read_text().replace('    check_catalogs = ["checks.json"]\n', ''))
            check_configuration('unloaded check catalog', '"project/pol-in-loop"',
                                "unknown check rule 'project/pol-in-loop'",
                                "load a catalog that declares this rule through 'check_catalogs'")

            configure('warnng', 'off')
            level_help = "choose 'off' to disable checks, 'warning' to report findings, or 'error' to block publication"
            check_configuration('invalid source check level', '"warnng"', "unknown check level 'warnng'", level_help)
            manifest.write_text(manifest.read_text().replace('"warnng"', '[]'))
            check_configuration('non-string source check level', '[]', 'the check level must be a string', level_help)
            configure('off', 'errror')
            check_configuration('invalid policy level', '"errror"', "unknown policy level 'errror'", level_help)
            manifest.write_text(manifest.read_text().replace('"errror"', '[]'))
            check_configuration('non-string policy level', '[]', 'the policy level must be a string', level_help)

            catalog.write_text(json.dumps(catalog_data, indent=2) + '\n')
            configure('error', 'off', rule='manual-rule')
            manual_cause = "check rule 'project/manual-rule' requires manual review"
            manual_help = "review this rule manually and set its level to 'off'"
            manual = check_configuration('manual rule', '"project/manual-rule"', manual_cause, manual_help,
                                         catalog_reason='manual-review')
            check_selected_configuration(manual_cause, manual_help, manual)
            configure('error', 'off', rule='unsupported-rule')
            check_configuration('unsupported rule', '"project/unsupported-rule"',
                                "check rule 'project/unsupported-rule' has no supported query",
                                "set this rule to 'off' or choose a supported check", catalog_reason='unsupported')
            assert executable.read_bytes() == before_configuration_errors
            configure('off', 'off', rule='manual-rule')
            assert not build('leave the manual rule disabled')
            check_program(executable, 0)
            configure('error', 'off')
            callee['callee'] = 42
            malformed = json.dumps(catalog_data, indent=2) + '\n'
            catalog.write_text(malformed)
            line, text = next((i, line) for i, line in enumerate(malformed.splitlines(), 1) if '"callee": 42' in line)
            column = text.index('42') + 1
            schema_error, events = traced_build(ycxx, scope, env, 'schema validation of a nested query', succeeds=False)
            diagnostic = '\n'.join(schema_error['diagnostics'])
            assert f'checks.json:{line}:{column}: error:' in diagnostic, diagnostic
            assert '/rules/0/check/query/all/0/callee' in diagnostic and '^~' in diagnostic, diagnostic
            [rejected] = [event for event in events if event.get('kind') == 'ProjectPlan'
                          and event.get('outcome') == 'failed']
            assert rejected['span'] == {'file': 'checks.json', 'line': line, 'column': column,
                                        'end_line': line, 'end_column': column + 2}, rejected

            callee['callee'] = 'device::poll'
            catalog.write_text(json.dumps(catalog_data))
            (scope / 'scanner.cc').write_text('''\
namespace device { int poll() { return 0; } }
int main() { while (true) { device::poll(); break; } return 0; }
''')
            (scope / 'main.cc').write_text('#include "config.h"\nint main() { return READY - 1; }\n')
            script = 'set -e\n"$1"\nprintf "%s\\n" "#define READY 1" > "$2"\n'
            host_project = f'''\
cpp.host_executable "scanner" {{
    sources = ["scanner.cc"]
    check_catalogs = ["checks.json"]
    checks = {{ "project/poll-in-loop" = "warning" }}
}}
generate "config" {{
    tool = "/bin/sh"
    args = ["-c", {json.dumps(script)}, "generator", input("scanner"), output("header")]
    inputs = {{ scanner = artifact("scanner", "executable") }}
    outputs = {{ header = "config.h" }}
}}
cpp.executable "app" {{
    sources = ["main.cc"]
    generated_headers = [artifact("config", "header")]
}}
'''
            manifest.write_text(host_project)
            host_warning = build('host tool check in warning mode')
            assert 'scanner.cc:' in host_warning and f'warning: {poll}' in host_warning, host_warning
            check_program(executable, 0)
            host_output = executable.read_bytes()
            manifest.write_text(host_project.replace('= "warning"', '= "error"'))
            host_error = build('host tool check blocks its consumer', succeeds=False)
            assert 'scanner.cc:' in host_error and f'error: {poll}' in host_error, host_error
            assert executable.read_bytes() == host_output
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-project-') as workspace:
        scope = Path(workspace).resolve()
        with tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
            env = env_for(runtime)
            try:
                executable, incremental = check_edit_sequence(ycxx, scope, env)
            finally:
                run_client(ycxx, scope, env, 'ctl', 'shutdown')

        # Keep the source paths and output name fixed while dropping resident and workspace state.
        shutil.rmtree(scope / '.ycxx')
        (scope / '.ycxx').mkdir()
        with tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
            env = env_for(runtime)
            try:
                summary, events = traced_build(ycxx, scope, env, 'cold build of final inputs')
                check_cold_actions(summary, events)
                assert executable.read_bytes() == incremental, 'incremental and cold executable bytes differ'
                check_program(executable, 31)
            finally:
                run_client(ycxx, scope, env, 'ctl', 'shutdown')

    check_nested_scope(ycxx)
    check_manifest_field_diagnostic(ycxx)
    check_invalid_manifest_field_encoding(ycxx)
    check_blocked_build_directory(ycxx)
    check_publication_diagnostic(ycxx)
    check_publication_escaped_path(ycxx)
    check_manifest_syntax_diagnostic(ycxx)
    check_missing_project_targets(ycxx)
    check_project_root_kind(ycxx)
    check_cached_link_diagnostic(ycxx)
    check_source_checks_and_policies(ycxx)


if __name__ == '__main__':
    main()
