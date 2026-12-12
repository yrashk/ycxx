"""Project diagnostics identify the library dependency that closes a cycle."""

import json
import os
from pathlib import Path
import sys
import tempfile

from project_build import action_keys, env_for, run_client, terminal_build, traced_build
from project_build_watch import Watch, replace_source
from project_rule_package import write_package
from runtime_dir import runtime_root
from trace_tui import Tui, plain_lines


CYCLE = '''\
cpp.executable "app" {
    sources = ["main.cc"]
    deps = ["left"]
}
cpp.library "left" {
    sources = ["left.cc"]
    deps = ["right"]
}
cpp.library "right" {
    sources = ["right.cc"]
    deps = ["left"]
}
'''
ACYCLIC = CYCLE.removesuffix('    deps = ["left"]\n}\n') + '}\n'
HEADLINE = "build.ycxx:11:13: error: 'right' depends on 'left', closing a C++ library dependency cycle"
NOTE = "build.ycxx:7:13: note: 'left' depends on 'right' here"
HELP = 'help: remove a dependency in the cycle or move shared code into a library both targets can use'
REPORT = f'''\
{HEADLINE}
  11 |     deps = ["left"]
     |             ^~~~~~
{NOTE}
  7 |     deps = ["right"]
    |             ^~~~~~~
{HELP}
'''


def check_report(summary, events):
    origins = [event for event in events if event.get('error_here')]
    assert len(origins) == 1, (summary, origins)
    [plan] = origins
    assert (plan['kind'], plan['outcome'], plan['errors']) == ('ProjectPlan', 'failed', REPORT), plan
    assert plan['span'] == {'file': 'build.ycxx', 'line': 11, 'column': 13, 'end_line': 11, 'end_column': 19}, plan
    assert summary['diagnostics'] == [REPORT] and not any(event.get('kind') == 'Link' for event in events), summary


def check_terminal_and_trace(ycxx, scope, env, report, colored_lines, *args):
    terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    status, stdout, ansi = terminal_build(ycxx, scope, terminal_env, *args)
    assert status == 1 and not stdout, (status, stdout, ansi)
    assert b'\x1b[1;31merror' in ansi and b'\x1b[1;32mhelp' in ansi, ansi
    if any(style == '36' for style, _ in colored_lines):
        assert b'\x1b[1;36mnote' in ansi, ansi
    for style, line in colored_lines:
        if '|' in line:
            caret = line.partition('|')[2].strip()
            assert f'\x1b[1;{style}m{caret}\x1b[0m'.encode() in ansi, ansi
    assert report.rstrip() in '\n'.join(plain_lines(ansi.decode().splitlines())), ansi

    browser = Tui(str(ycxx), scope, terminal_env, size=(39, 340),
                  command=['build', 'app', '--trace-engine=interactive', *args])

    def plan_has_failed(output):
        tree = [row.partition('│')[0] for row in Tui.frame_of(output)]
        return any('ProjectPlan(app) failed' in row for row in plain_lines(tree))

    def selected_plan(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        text = [row.strip() for row in plain_lines(pane)]
        return ('ProjectPlan' in text
                and all(any(f'\x1b[1;{style}m{line}\x1b[0m' in row for row in pane)
                        for style, line in colored_lines))

    try:
        assert browser.read_until(plan_has_failed, timeout=15), plain_lines(browser.last_frame())
        browser.send(b'x')
        assert browser.read_until(selected_plan, timeout=15), plain_lines(browser.last_frame())
    finally:
        browser.send(b'q')
        status, cooked = browser.wait()
        os.close(browser.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_cycle(ycxx, scope, env):
    (scope / 'build.ycxx').write_text(ACYCLIC, encoding='utf-8')
    for source in ('main', 'left', 'right'):
        (scope / f'{source}.cc').write_text(f'int {source}() {{ return 0; }}\n', encoding='utf-8')
    output = scope / '.ycxx/out/app'
    watch = Watch(ycxx, scope, env)
    try:
        watch.build('build before the cycle')
        published = output.read_bytes()
        replace_source(scope, 'build.ycxx', CYCLE)
        summary, events, watched = watch.build('introduce a library dependency cycle', succeeds=False)
        assert str(scope / 'build.ycxx') in watched, watched
        check_report(summary, events)
        assert output.read_bytes() == published
    finally:
        watch.close()

    check_report(*traced_build(ycxx, scope, env, 'reject the same cycle again', succeeds=False))
    check_terminal_and_trace(ycxx, scope, env, REPORT, (
        ('31', HEADLINE), ('31', '     |             ^~~~~~'),
        ('36', NOTE), ('36', '    |             ^~~~~~~'), ('32', HELP),
    ))
    for args in (('show', 'app'), ('show', 'app', '--tree'), ('build', 'app', '--dry-run')):
        result = run_client(ycxx, scope, env, *args)
        assert result.returncode == 1 and not result.stdout and result.stderr == REPORT, result
    shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': REPORT}, shown
    assert output.read_bytes() == published

    replace_source(scope, 'build.ycxx', CYCLE.replace('deps = ["right"]', 'deps = ["left"]'))
    summary, _ = traced_build(ycxx, scope, env, 'reject a self-dependency', succeeds=False)
    assert summary['diagnostics'] == [
        "build.ycxx:7:13: error: 'left' depends on 'left', closing a C++ library dependency cycle\n"
        '  7 |     deps = ["left"]\n'
        '    |             ^~~~~~\n' + HELP + '\n'
    ], summary

    replace_source(scope, 'build.ycxx', ACYCLIC)
    repaired, _ = traced_build(ycxx, scope, env, 'remove the dependency that closed the cycle')
    assert not repaired['diagnostics'] and output.read_bytes() == published, repaired


def check_generated_edge(ycxx, scope, env, compiler):
    package = scope / 'rules'
    package.mkdir()
    write_package(package, json.dumps(str(compiler)))
    (package / 'rules.cc').write_text('''\
#include "ycxx_rule_api.h"

extern "C" int ycxx_rule_plan_v1(const ycxx_rule_host_v1* host) {
    constexpr char definition[] = R"manifest(native.library "right" {
        sources = ["right.cc"]
        deps = ["left", "unused"]
    })manifest";
    return host->emit(host->context, definition, sizeof(definition) - 1);
}
''', encoding='utf-8')
    prefix = CYCLE.split('cpp.library "right"', 1)[0]
    replace_source(scope, 'build.ycxx', 'use plugin("rules/rules") as generated\n' +
                   prefix + 'generated.library "right" {}\n')
    report = (
        "build.ycxx:10:1: error: the rule output for 'right' depends on 'left', "
        "closing a C++ library dependency cycle\n"
        "build.ycxx:8:13: note: 'left' depends on 'right' here\n"
        '  8 |     deps = ["right"]\n'
        '    |             ^~~~~~~\n' + HELP + '\n'
    )
    for case, executes in (('resolve the generated dependency', True),
                           ('reuse the rule result that generated the dependency', False)):
        summary, events = traced_build(ycxx, scope, env, case, succeeds=False)
        origins = [event for event in events if event.get('error_here')]
        assert len(origins) == 1, (case, origins)
        [plan] = origins
        assert summary['diagnostics'] == [report] and plan['errors'] == report, (summary, plan)
        assert plan['kind'] == 'ProjectPlan' and plan['outcome'] == 'failed' and 'span' not in plan, plan
        assert ('right' in action_keys(events, 'RuleWorker')) == executes, (case, events)

    replace_source(scope, 'build.ycxx', 'use plugin("rules/rules") as generated\n' +
                   prefix + 'generated.library "right" { deps = ["left"] }\n')
    summary, _ = traced_build(ycxx, scope, env, 'the rule output retains an authored dependency', succeeds=False)
    assert summary['diagnostics'] == [report], summary
    headline, note, _, note_caret, help_line = report.splitlines()
    check_terminal_and_trace(ycxx, scope, env, report, (
        ('31', headline), ('36', note), ('36', note_caret), ('32', help_line),
    ))


def main():
    ycxx = Path(sys.argv[1]).resolve()
    compiler = Path(sys.argv[2]).absolute()
    with (tempfile.TemporaryDirectory(prefix='ycxx-library-cycle-') as root,
          tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime):
        scope = Path(root).resolve()
        env = env_for(runtime)
        try:
            check_cycle(ycxx, scope, env)
            check_generated_edge(ycxx, scope, env, compiler)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
