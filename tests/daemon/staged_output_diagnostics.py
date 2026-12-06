"""A staged generator keeps its structured output failure through the build result."""

import json
from pathlib import Path
import shutil
import sys
import tempfile

from project_build import action_keys, check_program, check_wire_output_terminal, env_for, run_client, traced_build
from project_build_watch import Watch, replace_source
from runtime_dir import runtime_root


WRITE_SOURCE = '''printf 'int selected_score() { return 17; }\\n' > "$1" || exit 1
'''
WRITE_NOTE = '''printf 'selected\\n' > "$2"'''
OUTPUTS = '    outputs = { source = "selected.cc" note = "target.txt" }'
HOST_HEADERS = Path(__file__).resolve().parents[2] / 'examples/project-build/host-generated-headers'


def definition(last_command):
    script = json.dumps(WRITE_SOURCE + last_command)
    return f'''\
generate "selected" {{
    tool = "/bin/sh"
    args = ["-c", {script}, "selected", output("source"), output("note")]
{OUTPUTS}
}}
cpp.executable "app" {{
    plan_inputs = {{ code = artifact("selected", "source") }}
    sources = ["main.cc", artifact("selected", "source")]
    runtime_assets = [artifact("selected", "note")]
}}
'''


def check_staged_output_failures(ycxx, scope, env):
    manifest = scope / 'build.ycxx'
    output = scope / '.ycxx/out/app'
    asset = scope / '.ycxx/assets/app/target.txt'
    good = definition(WRITE_NOTE)
    manifest.write_text(good)
    (scope / 'main.cc').write_text('int selected_score(); int main() { return selected_score(); }\n')
    traced_build(ycxx, scope, env, 'publish before staged collection fails')
    original = output.read_bytes(), asset.read_bytes()
    column = OUTPUTS.index('"target.txt"') + 1
    prior_column = OUTPUTS.index('"selected.cc"') + 1
    line = good.splitlines().index(OUTPUTS) + 1
    alias = '/bin/ln "$1" "$2"'
    for mode, command, cause, evidence in (
        ('missing', ':', 'did not produce required output',
         'help: make the tool write to "outputs/target.txt" before returning successfully'),
        ('directory', '/bin/mkdir "$2"', 'could not collect required output',
         'help: make the tool write a regular file at "outputs/target.txt"'),
        ('alias', alias, 'could not collect required output',
         'help: make the tool write each declared output to a separate regular file'),
    ):
        manifest.write_text(definition(command))
        summary, events = traced_build(ycxx, scope, env, f'staged {mode} output', succeeds=False)
        [origin] = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('outcome') == 'failed']
        [report] = summary['diagnostics']
        headline = f'build.ycxx:{line}:{column}: error: generator \'selected\' {cause} \'note\' ("target.txt")'
        assert report.startswith(headline) and evidence in report and origin['errors'] == report, (summary, origin)
        assert origin['span'] == {'file': 'build.ycxx', 'line': line, 'column': column,
                                  'end_line': line, 'end_column': column + len('"target.txt"')}, origin
        assert origin['key'] == 'selected' and origin['error_here'] and not action_keys(events, 'ProjectPlan', 'failed'), events
        if mode == 'directory':
            assert 'note: action output is not a regular file: target.txt' in report, report
        if mode == 'alias':
            prior = f'build.ycxx:{line}:{prior_column}: note: the same file also supplies output \'source\' ("selected.cc")'
            assert prior in report, report
            check_wire_output_terminal(ycxx, scope, env, report, generator='selected')
        assert (output.read_bytes(), asset.read_bytes()) == original, 'staged failure replaced published files'

    manifest.write_text(good)
    repaired, events = traced_build(ycxx, scope, env, 'repair staged generator and reuse its prior receipt')
    assert repaired['actions_executed'] == 0 and not action_keys(events, 'ExternalAction', 'failed'), (repaired, events)
    assert (output.read_bytes(), asset.read_bytes()) == original

    watch = Watch(ycxx, scope, env)
    try:
        watch.build('initial staged output')
        replace_source(scope, 'build.ycxx', definition(alias))
        summary, events, watched = watch.build('staged output alias during watch', succeeds=False)
        [origin] = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('error_here')]
        assert summary['diagnostics'] == [origin['errors']] and 'the same file also supplies output' in origin['errors'], summary
        assert str(manifest) in watched and (output.read_bytes(), asset.read_bytes()) == original, watched
        replace_source(scope, 'build.ycxx', good)
        watch.build('repair the staged output during watch')
    finally:
        watch.close()


def check_missing_host_output(ycxx, scope, env):
    shutil.copytree(HOST_HEADERS, scope, ignore=shutil.ignore_patterns('.ycxx'))
    executable = scope / '.ycxx/out/app'
    output_token = '"scanner_config.hh"'
    lines = (scope / 'build.ycxx').read_text().splitlines()
    [(line, excerpt)] = [(line, text) for line, text in enumerate(lines, 1) if output_token in text]
    column = excerpt.index(output_token) + 1
    marker = ' ' * (column - 1) + '^' + '~' * (len(output_token) - 1)
    writable = 'generate-scanner-header.sh'
    original = (scope / writable).read_text()
    traced_build(ycxx, scope, env, 'publish with the generated header for the host tool')
    check_program(executable, 17)
    installed = executable.read_bytes()
    replace_source(scope, writable, '#!/bin/sh\n:\n')
    try:
        summary, events = traced_build(ycxx, scope, env, 'header for the host tool was not generated', succeeds=False)
        [origin] = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('error_here')]
        [report] = summary['diagnostics']
        assert origin['key'] == 'scanner_config' and origin['errors'] == report, (summary, origin)
        assert origin['span'] == {'file': 'build.ycxx', 'line': line, 'column': column,
                                  'end_line': line, 'end_column': column + len(output_token)}, origin
        assert f'  {line} | {excerpt}\n    | {marker}\n' in report, report
        assert "generator 'scanner_config' did not produce required output 'header' (\"scanner_config.hh\")" in report, report
        assert 'help: make the tool write to "outputs/scanner_config.hh" before returning successfully' in report, report
        assert not action_keys(events, 'ProjectPlan', 'failed') and not action_keys(events, 'Link'), events
        assert executable.read_bytes() == installed
        check_wire_output_terminal(ycxx, scope, env, report, generator='scanner_config')
    finally:
        replace_source(scope, writable, original)
    _, events = traced_build(ycxx, scope, env, 'repair the host tool header generator')
    assert not action_keys(events, 'ExternalAction') and executable.read_bytes() == installed, events
    check_program(executable, 17)


if __name__ == '__main__':
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-staged-output-diagnostics-') as workspace,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        root = Path(workspace).resolve()
        scope = root / 'planning'
        scope.mkdir()
        env = env_for(runtime)
        try:
            check_staged_output_failures(ycxx, scope, env)
            check_missing_host_output(ycxx, root / 'host', env)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')
