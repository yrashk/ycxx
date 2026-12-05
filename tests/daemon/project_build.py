"""Cold and resident project builds agree across source and generator edits (#1255)."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from runtime_dir import runtime_root
from trace_tui import Tui, plain_lines


GENERATOR = r'''
IFS= read -r value < "$1" || exit 5
if [ "$value" = rejected ]; then
    printf 'partial\n' > "$2"
    printf 'schema rejected\n' >&2
    exit 7
fi
printf 'int wire() { return %s; }\n' "$value" > "$2" || exit 5
printf 'inline int header_value() { return 5; }\n' > "$3"
'''


def run_client(ycxx, cwd, env, *args):
    return subprocess.run([ycxx, *args], cwd=cwd, env=env, capture_output=True,
                          text=True, encoding='utf-8', timeout=120)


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
    outputs = {{ source = "wire.cc" header = "wire.h" }}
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


def traced_build(ycxx, scope, env, label, *args, succeeds=True, output='.ycxx/out/app'):
    p = run_client(ycxx, scope, env, 'build', 'app', '--trace-engine=json', *args)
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


def check_program(executable, expected):
    p = subprocess.run([executable], cwd=executable.parent, capture_output=True, timeout=30)
    assert p.returncode == expected, (executable, expected, p.returncode, p.stderr)


def check_edit_sequence(ycxx, scope, env):
    prepare(scope)
    executable = scope / '.ycxx' / 'out' / 'app'
    schema = scope / 'schema.txt'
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
    executable.unlink()
    summary, _ = traced_build(ycxx, scope, env, 'restore removed executable')
    assert summary['actions_executed'] == 0, summary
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

    schema.write_text('rejected\n')
    summary, events = traced_build(ycxx, scope, env, 'failed generator', succeeds=False)
    check_wire_action(summary, events, 'failed')
    assert any('schema rejected' in diagnostic for diagnostic in summary['diagnostics']), summary
    assert executable.read_bytes() == incremental, 'failed generator replaced the last successful output'
    check_program(executable, 31)
    schema.write_text('11\n')
    return executable, incremental


def env_for(runtime):
    drop = {'YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_NO_WATCH', 'YCXX_ROOT', 'YCXX_TRACE_ENGINE'}
    env = {key: value for key, value in os.environ.items() if key not in drop}
    env.update(YCXX_RUNTIME_DIR=runtime, YCXX_DAEMON_IDLE_EXIT='120',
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
            assert result.returncode == 1 and result.stderr == expected, result.stderr
            summary, events = traced_build(ycxx, scope, env, 'unknown manifest field', succeeds=False)
            assert expected in summary['diagnostics'], summary
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert event['outcome'] == 'failed' and event['errors'] == expected, event
            assert event['span'] == {'file': 'build.ycxx', 'line': 2, 'column': 5,
                                     'end_line': 2, 'end_column': 12}, event

            manifest.write_text(text.replace('}\n', '    sources = ["main.cpp"]\n}\n'))
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 1 and result.stderr == expected.removesuffix("help: did you mean 'sources'?\n"), result.stderr
            manifest.write_text(text.replace('soruces', 'sources'))
            result = run_client(ycxx, scope, env, 'build', 'app')
            assert result.returncode == 0 and not result.stderr, result.stderr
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
        try:
            entry_points = [('build', 'app'), ('show', 'app', '--format=json'), ('show', '--targets', '--format=json')]
            for args in entry_points:
                result = run_client(ycxx, scope, env, *args)
                assert result.returncode == 1 and not result.stdout and result.stderr == expected, (args, result.stderr)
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
            for args in entry_points:
                result = run_client(ycxx, scope, env, *args)
                assert result.returncode == 1 and result.stderr == expected_point, (args, result.stderr)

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
    check_manifest_syntax_diagnostic(ycxx)


if __name__ == '__main__':
    main()
