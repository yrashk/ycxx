"""Source-path diagnostics retain authored and generated manifest evidence."""

import json
from pathlib import Path
import sys
import tempfile

from project_build import action_keys, env_for, run_client, traced_build
from project_build_watch import Watch, replace_source
from project_library_cycle import check_terminal_and_trace
from project_rule_package import write_package
from runtime_dir import runtime_root


DOCUMENTATION = 'see: https://ycxx.org/guides/projects/#source-paths'
PARENT = '"../shared/main.cc"'
PARENT_CAUSE = "C++ source path '../shared/main.cc' contains a '..' component"
PARENT_HELP = ("help: write the path from the workspace root without '..' components. "
               'If the file is outside the workspace, move it inside first')
FILE_HELP = 'help: write a path from the workspace root that names a C++ source file'


def manifest(token):
    return f'cpp.executable "app" {{\n    sources = [{token}]\n}}\n'


def report_for(token, cause, help_line):
    return (f'build.ycxx:2:16: error: {cause}\n'
            f'  2 |     sources = [{token}]\n'
            f'    | {" " * 15}^{"~" * (len(token) - 1)}\n'
            f'{help_line}\n{DOCUMENTATION}\n')


def check_report(summary, events, report, line, column, end_column):
    origins = [event for event in events if event.get('error_here')]
    assert len(origins) == 1, (summary, origins)
    [plan] = origins
    assert (plan['kind'], plan['outcome'], plan['errors']) == ('ProjectPlan', 'failed', report), plan
    assert plan['span'] == dict(file='build.ycxx', line=line, column=column,
                                end_line=line, end_column=end_column), plan
    assert summary['diagnostics'] == [report] and not any(event.get('kind') == 'Link' for event in events), summary


def check_inspection(ycxx, scope, env, report):
    for args in (('show', 'app'), ('show', 'app', '--tree'), ('build', 'app', '--dry-run')):
        result = run_client(ycxx, scope, env, *args)
        assert result.returncode == 1 and not result.stdout and result.stderr == report, result
    shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': report}, shown


def check_authored(ycxx, scope, env):
    replace_source(scope, 'build.ycxx', manifest(PARENT))
    report = report_for(PARENT, PARENT_CAUSE, PARENT_HELP)
    for label in ('cold source-path rejection', 'reused rule result with an invalid source path'):
        summary, events = traced_build(ycxx, scope, env, label, succeeds=False)
        check_report(summary, events, report, 2, 16, 16 + len(PARENT))
    headline, _, caret, help_line, _ = report.splitlines()
    check_terminal_and_trace(ycxx, scope, env, report, (('31', headline), ('31', caret), ('32', help_line)))
    check_inspection(ycxx, scope, env, report)

    cases = [
        ('""', 'a C++ source path is empty', FILE_HELP),
        ('"/outside/main.cc"', "C++ source path '/outside/main.cc' is absolute",
         'help: write the path from the workspace root. If the file is outside the workspace, move it inside first'),
        ('".ycxx/out/main.cc"', "C++ source path '.ycxx/out/main.cc' uses '.ycxx', which is reserved for build state",
         "help: move the source out of '.ycxx' or use artifact(...) for a declared generator output"),
        ('"src/"', "C++ source path 'src/' does not name a file", FILE_HELP),
        (r'"/outside/strange\nmain.cc"', r"C++ source path '/outside/strange\u{a}main.cc' is absolute",
         'help: write the path from the workspace root. If the file is outside the workspace, move it inside first'),
    ]
    for token, cause, help_line in cases:
        replace_source(scope, 'build.ycxx', manifest(token))
        summary, events = traced_build(ycxx, scope, env, cause, succeeds=False)
        check_report(summary, events, report_for(token, cause, help_line), 2, 16, 16 + len(token))

    replace_source(scope, 'build.ycxx', manifest(PARENT).replace('\n', '\r'))
    summary, events = traced_build(ycxx, scope, env, 'manifest with CR line endings', succeeds=False)
    check_report(summary, events, report, 2, 16, 16 + len(PARENT))

    replace_source(scope, 'build.ycxx', manifest('"main.cc"'))
    watch = Watch(ycxx, scope, env)
    try:
        watch.build('build after repairing the path')
        executable = scope / '.ycxx/out/app'
        published = executable.read_bytes()
        replace_source(scope, 'build.ycxx', manifest(PARENT))
        summary, events, watched = watch.build('invalid source path during a live rebuild', succeeds=False)
        check_report(summary, events, report, 2, 16, 16 + len(PARENT))
        assert str(scope / 'build.ycxx') in watched and executable.read_bytes() == published, watched
        replace_source(scope, 'build.ycxx', manifest('"main.cc"'))
        summary, _, _ = watch.build('repair the path during a live rebuild')
        assert not summary['diagnostics'] and executable.read_bytes() == published, summary
    finally:
        watch.close()


def check_generated(ycxx, scope, env, compiler):
    package = scope / 'rules'
    package.mkdir()
    write_package(package, json.dumps(str(compiler)))
    worker = '''\
#include "ycxx_rule_api.h"

extern "C" int ycxx_rule_plan_v1(const ycxx_rule_host_v1* host) {
    constexpr char definition[] = R"manifest(native.executable "app" {
    sources = ["main.cc", "../shared/main.cc"]
})manifest";
    return host->emit(host->context, definition, sizeof(definition) - 1);
}
'''
    (package / 'rules.cc').write_text(worker, encoding='utf-8')
    invocation = 'generated.executable "app"'
    replace_source(scope, 'build.ycxx', 'use plugin("rules/rules") as generated\n' + invocation + ' {}\n')
    generated_column = len('    sources = ["main.cc", ') + 1
    report = (f"build.ycxx:2:1: error: output from rule package 'rules/rules': {PARENT_CAUSE}\n"
              f'  2 | {invocation} {{}}\n'
              f'    | ^{"~" * (len(invocation) - 1)}\n'
              f'<generated rule output>:2:{generated_column}: note: the rule emitted the invalid source path here\n'
              f'  2 |     sources = ["main.cc", {PARENT}]\n'
              f'    | {" " * (generated_column - 1)}^{"~" * (len(PARENT) - 1)}\n'
              'help: change the rule to emit a path from the workspace root to a C++ source file\n')
    for executes in (True, False):
        summary, events = traced_build(ycxx, scope, env, f'generated source path, evaluates rule={executes}', succeeds=False)
        check_report(summary, events, report, 2, 1, len(invocation) + 1)
        assert ('app' in action_keys(events, 'RuleWorker')) == executes, events
    headline, _, caret, note, _, generated_caret, help_line = report.splitlines()
    check_terminal_and_trace(ycxx, scope, env, report, (
        ('31', headline), ('31', caret), ('36', note), ('36', generated_caret), ('32', help_line),
    ))
    check_inspection(ycxx, scope, env, report)

    invocation_with_sources = ('use plugin("rules/rules") as generated\n' + invocation + ' {\n'
                               f'    sources = ["main.cc", {PARENT}]\n}}\n')
    replace_source(scope, 'build.ycxx', invocation_with_sources)
    authored = (f'build.ycxx:3:{generated_column}: error: {PARENT_CAUSE}\n'
                f'  3 |     sources = ["main.cc", {PARENT}]\n'
                f'    | {" " * (generated_column - 1)}^{"~" * (len(PARENT) - 1)}\n'
                f'{PARENT_HELP}\n{DOCUMENTATION}\n')
    summary, events = traced_build(ycxx, scope, env, 'the rule copies the authored sources list', succeeds=False)
    check_report(summary, events, authored, 3, generated_column, generated_column + len(PARENT))

    replace_source(scope, 'build.ycxx', 'use plugin("rules/rules") as generated\n' + invocation + ' {}\n')
    (scope / 'support.cc').write_text('int support() { return 1; }\n', encoding='utf-8')
    replace_source(scope, 'rules/rules.cc', worker.replace(PARENT, '"support.cc"'))
    summary, _ = traced_build(ycxx, scope, env, 'repair the path emitted by the rule')
    assert not summary['diagnostics'] and (scope / summary['output']).exists(), summary


def main():
    ycxx = Path(sys.argv[1]).resolve()
    compiler = Path(sys.argv[2]).absolute()
    with (tempfile.TemporaryDirectory(prefix='ycxx-source-path-') as root,
          tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime):
        scope = Path(root).resolve()
        env = env_for(runtime)
        (scope / 'main.cc').write_text('int main() {}\n', encoding='utf-8')
        (scope / '.ycxx').mkdir()
        try:
            check_authored(ycxx, scope, env)
            check_generated(ycxx, scope, env, compiler)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
