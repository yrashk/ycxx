"""Run bundled and project-owned C++ rule packages through the resident engine (#1257, #1281)."""

import base64
import json
import os
from pathlib import Path
import re
import shlex
import sys
import tempfile

from project_build import (
    check_program, check_wire_output_terminal, env_for, run_client, terminal_build, traced_build, tu_outcomes,
)
from project_build_watch import Watch, check_imported_manifest_watch, replace_source
from runtime_dir import runtime_root
from trace_tui import Tui, plain_lines


PACKAGE = 'tools/wire-rules'
STANDARD_PACKAGE = 'standard/rules'
PLUGIN_IMPORT = f'use plugin("{PACKAGE}/rules")'
EXECUTABLE = '''cpp.executable "app" {
    sources = ["main.cc", artifact("wire", "source")]
}
'''
REPLACEMENT_EXECUTABLE = '''cpp.executable "app" {
    sources = ["replacement.cc"]
}
'''
DUPLICATE_OUTPUT = ('duplicate-output', 'action.generate "wire" {\n    outputs = {}\n    outputs = {}\n}',
                    "invalid expansion for 'wire': duplicate field 'outputs'", 'first assignment of this field',
                    'keep one assignment for this field and combine the values if needed')
REJECTED_EXPANSIONS = (
    DUPLICATE_OUTPUT,
    ('wrong-target', 'action.generate "another" {}',
     "rule must emit a declaration named 'wire'", 'first declaration in the generated definition',
     'have the rule use the requested target name for its public declaration'),
    ('no-target', '# This definition contains no declarations.\n',
     "rule must emit a declaration named 'wire'", None,
     'have the rule use the requested target name for its public declaration'),
    ('unknown-primitive', 'wrong.primitive "wire" {}',
     "rule emitted unsupported primitive 'wrong.primitive'", 'the unsupported generated declaration is here',
     'emit action.generate, action.observe, native.executable, native.host_executable, or native.library'),
    ('nested-import', 'use plugin("tools/extra/rules") as extra\naction.generate "wire" {}',
     'rule expansions cannot import plugins', 'this import appears in the generated definition',
     'declare the plugin import in the workspace manifest'),
    ('private-after-native', 'native.executable "wire" {}\naction.generate "private" {}',
     'only an action.generate expansion can have private declarations', 'the generated public declaration is here',
     'emit private declarations only from a public action.generate declaration'),
    ('private-invalid-name', 'action.generate "wire" {}\naction.generate "dir/private" {}',
     'private rule declarations must be action.generate with local names', 'the invalid private declaration is here',
     'emit a private action.generate declaration whose name is a single path component'),
    ('private-conflict', 'action.generate "wire" {}\naction.generate "private" {}',
     "private action 'wire/private' conflicts with a workspace declaration", 'the conflicting generated declaration is here',
     'give the emitted private action a different local name'),
)
COLLECTION_FAILURES = (
    ('missing-output', 'exit 0', 'did not produce required output',
     'help: make the tool write to "outputs/wire.side" before returning successfully'),
    ('directory-output', '/bin/mkdir "$2"', 'could not collect required output',
     'help: make the tool write a regular file at "outputs/wire.side"'),
    ('alias-output', '/bin/ln "$1" "$2"', 'could not collect required output',
     'help: make the tool write each declared output to a separate regular file'),
)


def generator_declaration(kind, target, source):
    shell_command = json.dumps("printf '%s\\n' \"$1\" > \"$2\"")
    return f'''\
{kind} "{target}" {{
    tool = "/bin/sh"
    args = ["-c", {shell_command}, "generator", {json.dumps(source)}, output("source")]
    outputs = {{ source = "wire.cc" }}
}}
'''


def generator_plan(value):
    return generator_declaration('action.generate', 'wire', f'int wire_answer() {{ return {value}; }}')


def collection_plan(command):
    shell_command = json.dumps("printf 'int wire_answer() { return 17; }\\n' > \"$1\" || exit 5\n" + command)
    return f'''\
action.generate "wire" {{
    tool = "/bin/sh"
    args = ["-c", {shell_command}, "generator", output("source"), output("side")]
    outputs = {{ source = "wire.cc" side = "wire.side" }}
}}
'''


def plugin_source(generation):
    declarations = '\n'.join(
        f'constexpr char plan_{value}[] = R"plan({generator_plan(value)})plan";'
        for value in (7, 11, 17)
    )
    invalid_plan = generator_plan(17).replace('outputs =', 'ouptuts =')
    declarations += f'\nconstexpr char invalid_plan[] = R"plan({invalid_plan})plan";'
    rejected = '\n'.join(
        f'    if (setting == "{setting}\\n")\n        return emit(host, R"plan({definition})plan");'
        for setting, definition, *_ in REJECTED_EXPANSIONS
    )
    rejected += '\n' + '\n'.join(
        f'    if (setting == "{setting}\\n")\n        return emit(host, R"plan({collection_plan(command)})plan");'
        for setting, command, *_ in COLLECTION_FAILURES
    )
    return (r'''
#include "ycxx_rule_api.h"

#include <cstddef>
#include <cstdlib>
#include <string_view>

namespace {

std::string_view text(ycxx_rule_bytes_v1 bytes) {
    return {bytes.data, bytes.size};
}

template<std::size_t Size>
int emit(const ycxx_rule_host_v1* host, const char (&definition)[Size]) {
    return host->emit(host->context, definition, Size - 1);
}

''' + declarations + r'''

constexpr char executable[] = R"plan(native.executable "app" {
    sources = ["replacement.cc"]
})plan";
constexpr std::string_view generation = "@GENERATION@";

}  // namespace

extern "C" int ycxx_rule_plan_v1(const ycxx_rule_host_v1* host) {
    if (host->abi_version != YCXX_RULE_ABI_VERSION || host->struct_size < sizeof(*host))
        return 20;
    const std::string_view rule(host->rule);
    const std::string_view target(host->target);
    if (rule == "executable" && target == "app") {
        if (generation == "reject-executable")
            return 26;
        return emit(host, executable);
    }
    if (rule != "generator" || target != "wire")
        return 21;

    ycxx_rule_bytes_v1 bytes{};
    if (host->attribute(host->context, "mode", &bytes) != 1 || text(bytes) != "fixture")
        return 22;
    const int present = host->read(host->context, "settings.txt", &bytes);
    if (present == 0)
        return emit(host, plan_7);
    if (present != 1)
        return 23;

    const auto setting = text(bytes);
    if (setting == generation)
        return 24;
    if (setting == "fail\n")
        std::abort();
@REJECTED@
    if (setting == "11\n")
        return emit(host, plan_11);
    if (setting == "17\n")
        return emit(host, plan_17);
    if (setting == "invalid-plan\n")
        return emit(host, invalid_plan);
    return 25;
}
''').replace('@GENERATION@', generation).replace('@REJECTED@', rejected)


def write_package(package, tool, *, reject_native=False):
    link_mode = '-dynamiclib' if sys.platform == 'darwin' else '-shared'
    native_args = '    native_args = ["--ycxx-test-reject-native-rule"]\n' if reject_native else ''
    (package / 'build.ycxx').write_text(f'''\
host_action "rules" {{
    tool = {tool}
    args = ["-std=c++20", "-fPIC", "{link_mode}", "-Iinputs/sdk",
            input("source"), "-o", output("plugin")]
{native_args}    environment = {{ PATH = "/usr/bin:/bin" }}
    inputs = {{ source = "rules.cc" }}
    outputs = {{ plugin = "rules.so" }}
}}
''', encoding='utf-8')


def prepare(scope, compiler):
    (scope / '.ycxx').mkdir()
    package = scope / PACKAGE
    package.mkdir(parents=True)
    write_package(package, json.dumps(str(compiler)))
    (package / 'rules.cc').write_text(plugin_source('edition-one'), encoding='utf-8')
    manifest = PLUGIN_IMPORT + ' as wire\n' + '''\
wire.generator "wire" {
    mode = "fixture"
    reads = ["settings.txt"]
}
''' + EXECUTABLE
    (scope / 'build.ycxx').write_text(manifest, encoding='utf-8')
    (scope / 'main.cc').write_text('int wire_answer();\nint main() { return wire_answer(); }\n', encoding='utf-8')
    (scope / 'replacement.cc').write_text('int main() { return 41; }\n', encoding='utf-8')
    return manifest


def action_attempts(events):
    kinds = {'RulePackage', 'RuleWorker', 'ExternalAction'}
    return [event for event in events
            if event.get('kind') in kinds and event.get('outcome') in ('executed', 'failed')]


def check_actions(summary, events, *expected, failed=0):
    attempts = action_attempts(events)
    successes = sorted(event['kind'] for event in attempts if event['outcome'] == 'executed')
    assert summary['actions_executed'] == len(attempts) == len(expected) + failed, (expected, failed, attempts, summary)
    assert successes == sorted(expected), (expected, attempts)


def event_keys(events, kind, outcome='executed'):
    return sorted(event['key'] for event in events
                  if event.get('kind') == kind and event.get('outcome') == outcome)


def check_event_keys(events, kind, *expected, outcome='executed'):
    actual = event_keys(events, kind, outcome)
    assert actual == sorted(expected), (kind, outcome, expected, actual)


def compiler_attempts(events):
    return [(event['key'], event['outcome']) for event in action_attempts(events)
            if event['kind'] == 'RulePackage']


def check_compiler_attempts(events, package, *expected):
    actual = compiler_attempts(events)
    wanted = [(f'{package} via {compiler}', outcome) for compiler, outcome in expected]
    assert actual == wanted, (wanted, actual)


def check_standard(ycxx, scope, env):
    manifest = generator_declaration(
        'generate', 'standard_wire',
        'int core_answer(); int wire_answer() { return core_answer() + 29; }',
    ) + '''\
cpp.library "core" {
    sources = ["core.cc"]
}
cpp.executable "app" {
    sources = ["main.cc", artifact("standard_wire", "source")]
    deps = ["core"]
}
'''
    (scope / 'build.ycxx').write_text(manifest, encoding='utf-8')
    (scope / 'core.cc').write_text('int core_answer() { return 3; }\n', encoding='utf-8')
    executable = scope / '.ycxx' / 'out' / 'app'

    summary, events = traced_build(ycxx, scope, env, 'cold bundled provider')
    attempts = compiler_attempts(events)
    if sys.platform == 'linux' or len(attempts) == 1:
        check_compiler_attempts(events, STANDARD_PACKAGE, (ycxx, 'executed'))
    else:
        assert len(attempts) >= 2 and attempts[0] == (f'{STANDARD_PACKAGE} via {ycxx}', 'failed'), attempts
        assert all(outcome == 'failed' for _, outcome in attempts[:-1]), attempts
        assert attempts[-1][1] == 'executed', attempts
        for key, _ in attempts:
            assert key.startswith(f'{STANDARD_PACKAGE} via '), attempts
            assert Path(key.split(' via ', 1)[1]).is_absolute(), attempts
    check_actions(summary, events, 'RulePackage', 'RuleWorker', 'RuleWorker', 'RuleWorker', 'ExternalAction',
                  failed=len(attempts) - 1)
    check_event_keys(events, 'RuleWorker', 'app', 'core', 'standard_wire')
    check_event_keys(events, 'ExternalAction', 'standard_wire')
    for source in ('main.cc', 'core.cc', 'wire.cc'):
        assert 'executed' in tu_outcomes(events, source), ('bundled provider did not compile', source)
    assert event_keys(events, 'Link'), 'bundled provider did not reach the native linker'
    check_program(executable, 32)
    original = executable.read_bytes()

    summary, events = traced_build(ycxx, scope, env, 'warm bundled provider')
    check_actions(summary, events)
    assert not event_keys(events, 'Link'), 'warm bundled provider linked again'
    assert executable.read_bytes() == original, 'warm bundled provider changed the output'


def check_private_primitives(ycxx, scope, env):
    native_library = '''\
native.library "core" {
    sources = ["core.cc"]
}
cpp.executable "app" {
    sources = ["replacement.cc"]
    deps = ["core"]
}
'''
    native_executable = '''\
native.executable "app" {
    sources = ["replacement.cc"]
}
'''
    external_action = generator_plan(7) + EXECUTABLE
    for kind, manifest in [('native.executable', native_executable),
                           ('native.library', native_library),
                           ('action.generate', external_action)]:
        (scope / 'build.ycxx').write_text(manifest, encoding='utf-8')
        summary, events = traced_build(ycxx, scope, env, f'direct {kind}', succeeds=False)
        assert any(f"primitive '{kind}' can only be emitted by a rule" in diagnostic
                   for diagnostic in summary['diagnostics']), summary
        assert not event_keys(events, 'Link'), (kind, 'a direct primitive reached the native linker')
        assert not event_keys(events, 'ExternalAction'), (kind, 'a direct primitive ran a tool')


def daemon_pid(ycxx, scope, env):
    status = run_client(ycxx, scope, env, 'ctl', 'status')
    assert status.returncode == 0, status.stderr
    pids = [line.removeprefix('pid: ') for line in status.stdout.splitlines() if line.startswith('pid: ')]
    assert len(pids) == 1, status.stdout
    return int(pids[0])


def check_malformed_package(ycxx, scope, env, executable):
    pid = daemon_pid(ycxx, scope, env)
    manifest = scope / PACKAGE / 'build.ycxx'
    valid = manifest.read_bytes()
    output_line = b'    outputs = { plugin = "rules.so" }\n'
    duplicate_package = valid.replace(output_line, output_line + b'    outputs = {}\n')
    previous = executable.read_bytes()
    try:
        manifest.write_text('cpp.executable "rules" { sources = ["rules.cc"] }\n', encoding='utf-8')
        summary, events = traced_build(ycxx, scope, env, 'non-host plugin package target', succeeds=False)
        check_actions(summary, events)
        assert any('rule package target must be a host_action' in diagnostic
                   for diagnostic in summary['diagnostics']), summary
        assert executable.read_bytes() == previous, 'malformed package changed the existing executable'

        manifest.write_bytes(valid.replace(b'outputs =', b'ouptuts ='))
        summary, events = traced_build(ycxx, scope, env, 'mistyped package field', succeeds=False)
        check_actions(summary, events)
        expected = (
            f'{PACKAGE}/build.ycxx:7:5: error: unknown field \'ouptuts\' for host_action\n'
            '  7 |     ouptuts = { plugin = "rules.so" }\n'
            '    |     ^~~~~~~\n'
            f"note: while planning rule package '{PACKAGE}/rules'\n"
            "help: did you mean 'outputs'?\n"
        )
        assert expected in summary['diagnostics'], summary
        [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
        assert event['errors'] == expected, event
        assert event['span'] == {'file': f'{PACKAGE}/build.ycxx', 'line': 7, 'column': 5,
                                 'end_line': 7, 'end_column': 12}, event
        terminal = run_client(ycxx, scope, env, 'build', 'app')
        # The terminal ends a failed build with its summary line (#2658).
        assert terminal.returncode == 1, terminal.stderr
        assert terminal.stderr.removeprefix(expected).startswith('Build failed · app ('), terminal.stderr
        assert executable.read_bytes() == previous, 'a package typo changed the existing executable'

        manifest.write_bytes(valid.replace(b'outputs =', b'"ouptuts\xff" ='))
        summary, events = traced_build(ycxx, scope, env, 'invalid UTF-8 in an imported package field', succeeds=False)
        [event] = [item for item in events if item.get('kind') == 'ProjectPlan']
        [report] = summary['diagnostics']
        assert report == event['errors'] and report.startswith(
            f"{PACKAGE}/build.ycxx:7:5: error: unknown field 'ouptuts\\xff' for host_action\n"), report
        assert '  7 |     "ouptuts?" = { plugin = "rules.so" }\n' in report, report
        assert f"note: while planning rule package '{PACKAGE}/rules'" in report, report
        assert event['span'] == {'file': f'{PACKAGE}/build.ycxx', 'line': 7, 'column': 5,
                                 'end_line': 7, 'end_column': 15}, event
        terminal = run_client(ycxx, scope, env, 'build', 'app')
        assert terminal.returncode == 1 and terminal.stderr.startswith(report), terminal
        assert executable.read_bytes() == previous
        manifest.write_bytes(valid.replace(b'outputs =', b'ouptuts ='))

        watch = Watch(ycxx, scope, env)
        try:
            summary, events, watched = watch.build('watch mistyped package field', succeeds=False)
            assert expected in summary['diagnostics'] and str(manifest) in watched, (summary, watched)
            assert any(event.get('kind') == 'ProjectPlan' and event.get('errors') == expected
                       for event in events), events
            restored = scope / '.ycxx' / 'restore-package-manifest'
            restored.write_bytes(valid.replace(output_line, output_line.replace(b'outputs', b'ouptuts') + output_line))
            restored.replace(manifest)
            summary, _, _ = watch.build('watch removes stale package suggestion', succeeds=False)
            assert expected.removesuffix("help: did you mean 'outputs'?\n") in summary['diagnostics'], summary

            restored.write_bytes(duplicate_package)
            restored.replace(manifest)
            summary, events, watched = watch.build('watch duplicate field in package source', succeeds=False)
            duplicate = (
                f"{PACKAGE}/build.ycxx:8:5: error: duplicate field 'outputs'\n"
                '  8 |     outputs = {}\n'
                '    |     ^~~~~~~\n'
                f'{PACKAGE}/build.ycxx:7:5: note: first assignment of this field\n'
                '  7 |     outputs = { plugin = "rules.so" }\n'
                '    |     ^~~~~~~\n'
                f"note: while planning rule package '{PACKAGE}/rules' required by rule 'app'\n"
                'help: keep one assignment for this field and combine the values if needed\n'
            )
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            assert summary['diagnostics'] == [duplicate] and event['errors'] == duplicate, (summary, event)
            assert event['outcome'] == 'failed' and event['span'] == {
                'file': f'{PACKAGE}/build.ycxx', 'line': 8, 'column': 5, 'end_line': 8, 'end_column': 12,
            }, event
            assert str(manifest) in watched and executable.read_bytes() == previous, (watched, summary)
            built = run_client(ycxx, scope, env, 'build', 'app')
            assert built.returncode == 1 and built.stderr.startswith(duplicate + 'Build failed · app ('), built
            direct, direct_events = traced_build(ycxx, scope, env, 'duplicate package field in build', succeeds=False)
            [direct_plan] = [origin for origin in direct_events if origin.get('kind') == 'ProjectPlan']
            assert direct['diagnostics'] == [duplicate] and direct_plan['errors'] == duplicate, direct_plan
            assert direct_plan['outcome'] == 'failed' and direct_plan['span'] == event['span'], direct_plan

            terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(42, 240),
                           command=['build', 'app', '--trace-engine=interactive'])

            def displays_package_error(output):
                frame = Tui.frame_of(output)
                return (any('\x1b[1;31m' in row and f'{PACKAGE}/build.ycxx:8:5' in row for row in frame)
                        and any('\x1b[1;36m' in row and 'first assignment' in row for row in frame)
                        and any('\x1b[1;32m' in row and 'keep one assignment' in row for row in frame))

            try:
                assert terminal.read_until(lambda output: b'ycxx trace' in output, timeout=15)
                terminal.send(b'x')
                assert terminal.read_until(displays_package_error, timeout=15), plain_lines(terminal.last_frame())
            finally:
                terminal.send(b'q')
                status, cooked = terminal.wait()
                os.close(terminal.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            malformed = manifest.read_bytes()
            restored.write_bytes(malformed.replace(b'plugin = "rules.so"', b'plugin = "edited.so"'))
            restored.replace(manifest)
            summary, events, _ = watch.build('refresh the earlier duplicate field excerpt', succeeds=False)
            refreshed = duplicate.replace('plugin = "rules.so"', 'plugin = "edited.so"')
            assert summary['diagnostics'] == [refreshed], (summary, events)
            assert executable.read_bytes() == previous, 'changing bad syntax replaced the last executable'

            restored.write_bytes(valid)
            restored.replace(manifest)
            summary, events, _ = watch.build('watch repaired package field')
            check_actions(summary, events)
        finally:
            watch.close()
    finally:
        manifest.write_bytes(valid)

    check_imported_manifest_watch(ycxx, scope, env, f'{PACKAGE}/build.ycxx', duplicate_package.decode(), 8,
                                  f"while planning rule package '{PACKAGE}/rules' required by rule 'app'")

    workspace_manifest = scope / 'build.ycxx'
    workspace_definition = workspace_manifest.read_text(encoding='utf-8')
    tab_path = 'tools/with\ttab'
    tab_package = scope / tab_path
    tab_package.mkdir()
    tab_manifest = tab_package / 'build.ycxx'
    tab_manifest.write_bytes(valid.replace(output_line, output_line + b'    outputs = {}\n'))
    workspace_manifest.write_text(workspace_definition.replace(f'{PACKAGE}/rules', r'tools/with\ttab/rules'),
                                  encoding='utf-8')
    try:
        summary, events = traced_build(ycxx, scope, env, 'physical package path contains a tab', succeeds=False)
        [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
        assert event['span']['file'] == f'{tab_path}/build.ycxx', event
        visible_path = r'tools/with\u{9}tab/build.ycxx'
        assert f'{visible_path}:7:5: note: first assignment' in summary['diagnostics'][0], summary
        terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR='', YCXX_CLIPBOARD='osc52'),
                       size=(42, 240), command=['build', 'app', '--trace-engine=interactive'])
        try:
            assert terminal.read_until(lambda output: b'ycxx trace' in output, timeout=15)
            terminal.send(b'x')
            assert terminal.read_until(lambda out: any(f'{visible_path}:8:5' in row for row in Tui.frame_of(out)),
                                       timeout=15), plain_lines(terminal.last_frame())
            terminal.send(b'p')
            location = f'{tab_path}/build.ycxx:8:5'.encode()
            assert terminal.read_until(lambda out: base64.b64encode(location) in out
                                       and f'copied {visible_path}:8:5'.encode() in out, timeout=15)
        finally:
            terminal.send(b'q')
            status, cooked = terminal.wait()
            os.close(terminal.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
        tab_manifest.write_bytes(valid.replace(b'outputs =', b'outputs  '))
        summary, events = traced_build(ycxx, scope, env, 'missing assignment in a package with a tab', succeeds=False)
        assert f"help: insert '= ' at {visible_path}:7:" in summary['diagnostics'][0], (summary, events)

        # by design: a Linux filesystem can store an invalid UTF-8 byte in a filename.
        if sys.platform == 'linux':
            raw_package = scope / os.fsdecode(b'tools/invalid_\xff')
            raw_package.mkdir()
            (raw_package / 'build.ycxx').write_bytes(
                b'host_action "rules" {\r    outputs = {}\r    outputs = {}\r}\r')
            workspace_manifest.write_bytes(workspace_definition.encode().replace(
                f'{PACKAGE}/rules'.encode(), b'tools/invalid_\xff/rules'))
            summary, events = traced_build(ycxx, scope, env, 'unrepresentable package path with CR', succeeds=False)
            [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
            [report] = summary['diagnostics']
            invalid_path = r'tools/invalid_\xff/build.ycxx'
            assert f"{invalid_path}:3:5: error: duplicate field 'outputs'" in report, report
            assert f'{invalid_path}:2:5: note: first assignment' in report, report
            assert event['errors'] == report and 'span' not in event, event
            [histogram] = [entry['summary']['histogram'] for entry in events if 'summary' in entry]
            assert any(group['file'] == '(no source)' for group in histogram['by_file']), histogram
    finally:
        workspace_manifest.write_text(workspace_definition, encoding='utf-8')

    summary, events = traced_build(ycxx, scope, env, 'restored package after malformed target')
    check_actions(summary, events)
    assert daemon_pid(ycxx, scope, env) == pid, 'malformed package restarted the daemon'
    check_program(executable, 41)


def check_expansion_views(ycxx, scope, env, report, cause, evidence, help_text, *, related=(), inspect=True,
                          related_caret=None):
    built = run_client(ycxx, scope, env, 'build', 'app')
    assert built.returncode == 1 and not built.stdout and built.stderr.startswith(report + 'Build failed · app ('), built
    if inspect:
        shown = run_client(ycxx, scope, env, 'show', 'app')
        assert shown.returncode == 1 and not shown.stdout and shown.stderr == report, shown
        shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
        assert shown.returncode == 1 and not shown.stdout and json.loads(shown.stderr) == {'error': report}, shown

    note_color = re.compile(r'\x1b\[1;36m[^\x1b]*note(?:: [^\x1b]*)?\x1b\[0m')
    caret_color = re.compile(r'\x1b\[1;36m[^\x1b]*\^~~~~~~\x1b\[0m')
    if related_caret is not None:
        caret_color = re.compile(r'\x1b\[1;36m[^\x1b]*' + re.escape(related_caret) + r'\x1b\[0m')

    def shows_related_excerpts(styled, margin=''):
        rows = [row.removeprefix(margin).rstrip() for row in plain_lines(styled)]
        return all(any(tuple(rows[index:index + 3]) == excerpt
                       and note_color.search(styled[index]) and caret_color.search(styled[index + 2])
                       for index in range(len(rows) - 2)) for excerpt in related)

    terminal_env = dict(env, TERM='xterm-256color', NO_COLOR='')
    for command in (['build', 'app'], ['show', 'app']):
        if command[0] == 'show' and not inspect:
            continue
        terminal = Tui(str(ycxx), scope, terminal_env, command=command)
        try:
            status, cooked = terminal.wait()
        finally:
            os.close(terminal.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (command, status, cooked)
        output = terminal.out
        assert b'\x1b[1;31merror\x1b[0m: output from rule package' in output, output
        assert b'\x1b[1;32mhelp\x1b[0m: ' + help_text.encode() in output, output
        if evidence:
            assert b'\x1b[1;36mnote\x1b[0m: ' + evidence.encode() in output, output
        assert shows_related_excerpts(output.decode().splitlines()), output

    terminal = Tui(str(ycxx), scope, terminal_env, size=(42, 360), command=['build', 'app', '--trace-engine=interactive'])

    def plan_has_failed(output):
        tree = [row.partition('│')[0] for row in Tui.frame_of(output)]
        if not inspect and any('ProjectPlan(app)' in row and cause in row for row in plain_lines(tree)):
            return True
        return any('ProjectPlan(app) failed' in row for row in plain_lines(tree))

    def shows_rejection(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        rows = [row.strip() for row in plain_lines(pane)]
        visible = ''.join(' '.join(rows).split())
        return ('ProjectPlan' in rows and ''.join(cause.split()) in visible and ''.join(help_text.split()) in visible
                and any('\x1b[1;31m' in row and 'error: output from rule package' in row for row in pane)
                and any('\x1b[1;32m' in row and 'help:' in row for row in pane)
                and shows_related_excerpts(pane, ' ')
                and (not evidence or any('\x1b[1;36m' in row and f'note: {evidence}' in plain_lines([row])[0]
                                         for row in pane)))

    try:
        assert terminal.read_until(plan_has_failed, timeout=15), plain_lines(terminal.last_frame())
        terminal.send(b'x')
        assert terminal.read_until(shows_rejection, timeout=15), plain_lines(terminal.last_frame())
    finally:
        terminal.send(b'q')
        status, cooked = terminal.wait()
        os.close(terminal.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_rejected_expansions(ycxx, scope, env, executable):
    settings = scope / 'settings.txt'
    manifest = scope / 'build.ycxx'
    definition = manifest.read_text(encoding='utf-8')
    previous = executable.read_bytes()
    invocation = 'wire.generator "wire"'
    for setting, _, cause, evidence, help_text in REJECTED_EXPANSIONS:
        settings.write_text(setting + '\n', encoding='utf-8')
        if setting == 'private-conflict':
            manifest.write_text(definition + '\ngenerate "wire/private" {}\n', encoding='utf-8')
        try:
            summary, events = traced_build(ycxx, scope, env, setting, succeeds=False)
            [report] = summary['diagnostics']
            check_expansion_views(ycxx, scope, env, report, cause, evidence, help_text)
        finally:
            if setting == 'private-conflict':
                manifest.write_text(definition, encoding='utf-8')
        [event] = [entry for entry in events if entry.get('kind') == 'ProjectPlan']
        assert event['outcome'] == 'failed' and event['span'] == {
            'file': 'build.ycxx', 'line': 2, 'column': 1, 'end_line': 2, 'end_column': len(invocation) + 1,
        }, event
        assert report == event['errors'], (report, event)
        assert f"build.ycxx:2:1: error: output from rule package '{PACKAGE}/rules': {cause}" in report, report
        assert f'  2 | {invocation} {{\n    | ^{"~" * (len(invocation) - 1)}\n' in report, report
        assert report.endswith(f'help: {help_text}\n'), report
        if evidence:
            assert '<generated rule output>:' in report and f'note: {evidence}' in report, report
        else:
            assert '<generated rule output>:' not in report, report
        if setting == 'private-conflict':
            assert 'note: the workspace already declares this name here' in report, report
            assert 'generate "wire/private" {}' in report, report
        assert 'wire' in event_keys(events, 'RuleWorker') and not event_keys(events, 'Link'), events
        assert executable.read_bytes() == previous, 'a rejected definition replaced the last executable'

    settings.write_text('duplicate-output\n', encoding='utf-8')
    summary, _ = traced_build(ycxx, scope, env, 'duplicate-output', succeeds=False)
    cached, events = traced_build(ycxx, scope, env, 'cached duplicate-output', succeeds=False)
    assert not event_keys(events, 'RuleWorker'), events
    assert cached['diagnostics'] == summary['diagnostics'], (cached, summary)
    report = cached['diagnostics'][0]
    snapshots = {path: (path.read_bytes(), path.stat().st_mtime_ns)
                 for path in (scope / '.ycxx' / 'rules').glob('target-*.json')}
    assert snapshots, 'the failed build did not save the rule output'
    _, _, cause, evidence, help_text = DUPLICATE_OUTPUT
    related = tuple((f'<generated rule output>:{line}:5: note: {note}',
                     f'  {line} |     outputs = {{}}', '    |     ^~~~~~~')
                    for line, note in ((3, 'the generated definition fails to parse here'),
                                       (2, 'first assignment of this field')))
    check_expansion_views(ycxx, scope, env, report, cause, evidence, help_text, related=related)
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 1 and not preview.stdout and preview.stderr == report, preview
    assert f'  2 | {invocation} {{\n    | ^{"~" * (len(invocation) - 1)}\n' in preview.stderr, preview
    for excerpt in related:
        assert '\n'.join(excerpt) + '\n' in preview.stderr, preview
    terminal_env = dict(env, TERM='xterm')
    terminal_env.pop('NO_COLOR', None)
    status, output, log = terminal_build(ycxx, scope, terminal_env, '--dry-run')
    assert status == 1 and not output, (status, output, log)
    assert b'\x1b[1;31merror\x1b[0m: output from rule package' in log, log
    assert b'\x1b[1;36mnote\x1b[0m: first assignment of this field' in log, log
    assert b'\x1b[1;32mhelp\x1b[0m:' in log, log
    assert {path: (path.read_bytes(), path.stat().st_mtime_ns)
            for path in (scope / '.ycxx' / 'rules').glob('target-*.json')} == snapshots
    assert executable.read_bytes() == previous, 'preview replaced the last executable'
    settings.write_text('11\n', encoding='utf-8')
    traced_build(ycxx, scope, env, 'repair the emitted definition')
    assert executable.read_bytes() == previous, 'repairing the definition changed the equivalent output'

    watch = Watch(ycxx, scope, env)
    try:
        watch.build('watch the valid expansion')
        replace_source(scope, 'settings.txt', 'duplicate-output\n')
        failed, events, paths = watch.build('reject the newly malformed expansion', succeeds=False)
        assert failed['diagnostics'] == cached['diagnostics'] and str(settings) in paths, (failed, paths)
        assert event_keys(events, 'ProjectPlan', outcome='failed') == ['app'], events
        assert executable.read_bytes() == previous, 'watch replaced the executable after rejected output'
        replace_source(scope, 'settings.txt', '11\n')
        watch.build('watch the repaired expansion')
        assert executable.read_bytes() == previous, 'watch did not restore the equivalent build'
    finally:
        watch.close()


def check_package(ycxx, scope, env, compiler):
    manifest = prepare(scope, compiler)
    preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
    assert preview.returncode == 0 and 'needs a current rule result' in preview.stdout, preview
    assert not preview.stderr and not list((scope / '.ycxx').iterdir()), preview
    check_standard(ycxx, scope, env)
    (scope / 'build.ycxx').write_text(manifest, encoding='utf-8')
    executable = scope / '.ycxx' / 'out' / 'app'
    settings = scope / 'settings.txt'

    summary, events = traced_build(ycxx, scope, env, 'cold rule package')
    check_actions(summary, events, 'RulePackage', 'RuleWorker', 'RuleWorker', 'ExternalAction')
    check_compiler_attempts(events, f'{PACKAGE}/rules', (compiler, 'executed'))
    check_event_keys(events, 'RuleWorker', 'app', 'wire')
    assert event_keys(events, 'Link'), 'standard app and custom generator did not reach the native linker'
    check_program(executable, 7)
    initial = executable.read_bytes()

    summary, events = traced_build(ycxx, scope, env, 'warm rule package')
    check_actions(summary, events)
    assert executable.read_bytes() == initial, 'warm build changed the output'

    (scope / PACKAGE / 'rules.cc').write_text(plugin_source('edition-two'), encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'new library, equivalent rule')
    check_actions(summary, events, 'RulePackage', 'RuleWorker')
    assert executable.read_bytes() == initial, 'equivalent expansion changed the executable'

    settings.write_text('11\n', encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'create previously missing tracked input')
    check_actions(summary, events, 'RuleWorker', 'ExternalAction')
    assert 'executed' in tu_outcomes(events, 'wire.cc'), 'new rule output did not compile'
    check_program(executable, 11)
    before_failure = executable.read_bytes()
    check_rejected_expansions(ycxx, scope, env, executable)

    settings.write_text('fail\n', encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'worker failure', succeeds=False)
    assert summary['diagnostics'], 'a failing rule must explain the failure'
    check_actions(summary, events, failed=1)
    assert executable.read_bytes() == before_failure, 'a failed rule replaced the last successful output'
    check_program(executable, 11)

    settings.write_text('invalid-plan\n', encoding='utf-8')
    definition = scope / 'build.ycxx'
    definition.write_bytes(manifest.replace('\n', '\r \n', 1).encode('utf-8'))
    field_cause = "unknown field 'ouptuts' for wire.generator"
    field_note = 'the rule emitted the unknown field here'
    field_help = "change the rule to emit 'outputs' instead of 'ouptuts'"
    generated = generator_plan(17).replace('outputs =', 'ouptuts =').splitlines()
    [(line, source)] = [(i, text) for i, text in enumerate(generated, 1) if 'ouptuts =' in text]
    related = (f'<generated rule output>:{line}:5: note: {field_note}', f'  {line} | {source}', '    |     ^~~~~~~')
    try:
        summary, events = traced_build(ycxx, scope, env, 'invalid emitted field', succeeds=False)
        [event] = [entry for entry in events if entry.get('kind') == 'ProjectPlan']
        [report] = summary['diagnostics']
        assert report == event['errors'] and event['outcome'] == 'failed', event
        assert report.startswith(f"build.ycxx:3:1: error: output from rule package '{PACKAGE}/rules': {field_cause}\n"), report
        assert '\n'.join(related) + '\n' in report and report.endswith(f'help: {field_help}\n'), report
        invocation = 'wire.generator "wire"'
        assert f'  3 | {invocation} {{\n    | ^{"~" * (len(invocation) - 1)}\n' in report, report
        assert event['span'] == {'file': 'build.ycxx', 'line': 3, 'column': 1,
                                 'end_line': 3, 'end_column': len(invocation) + 1}, event
        cached, replay = traced_build(ycxx, scope, env, 'cached invalid emitted field', succeeds=False)
        assert cached['diagnostics'] == [report] and not event_keys(replay, 'RuleWorker'), replay
        check_expansion_views(ycxx, scope, env, report, field_cause, field_note, field_help, related=(related,))
        preview = run_client(ycxx, scope, env, 'build', 'app', '--dry-run')
        assert preview.returncode == 1 and not preview.stdout and preview.stderr == report, preview
        assert executable.read_bytes() == before_failure, 'an invalid expansion replaced the last successful output'
    finally:
        definition.write_text(manifest, encoding='utf-8')
    settings.write_text('11\n', encoding='utf-8')
    traced_build(ycxx, scope, env, 'repair the emitted field')
    check_program(executable, 11)

    for setting, _, cause, help_line in COLLECTION_FAILURES:
        settings.write_text(setting + '\n', encoding='utf-8')
        summary, events = traced_build(ycxx, scope, env, setting, succeeds=False)
        [report] = summary['diagnostics']
        [action] = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('error_here')]
        assert report.startswith(f"ycxx: error: generator 'wire' {cause} 'side' (\"wire.side\")"), report
        assert action['errors'] == report and 'span' not in action, action
        assert f'{help_line}\n' in report, report
        if setting == 'alias-output':
            assert 'note: the same file also supplies output \'source\' ("wire.cc")\n' in report, report
        check_event_keys(events, 'RuleWorker', 'wire')
        cached, cached_events = traced_build(ycxx, scope, env, f'cached rule for {setting}', succeeds=False)
        [cached_action] = [event for event in cached_events if event.get('error_here') and event['kind'] == 'ExternalAction']
        assert cached['diagnostics'] == [report] and cached_action['errors'] == report, (cached, cached_action)
        assert 'span' not in cached_action and not event_keys(cached_events, 'RuleWorker'), cached_events
        check_wire_output_terminal(ycxx, scope, env, report, has_source=False)
        assert executable.read_bytes() == before_failure, 'a failed generated action replaced the last successful output'

    settings.write_text('17\n', encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'worker recovery')
    check_actions(summary, events, 'RuleWorker', 'ExternalAction')
    check_program(executable, 17)

    # Keep the cpp.executable declaration byte for byte and replace only its provider.
    (scope / 'build.ycxx').write_text(PLUGIN_IMPORT + ' as cpp\n' + manifest, encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'explicit replacement of the cpp provider')
    check_actions(summary, events, 'RuleWorker')
    check_event_keys(events, 'RuleWorker', 'app')
    assert 'executed' in tu_outcomes(events, 'replacement.cc'), 'cpp override did not select its native source'
    assert event_keys(events, 'Link'), 'cpp override did not reach the native linker'
    check_program(executable, 41)
    replaced = executable.read_bytes()

    summary, events = traced_build(ycxx, scope, env, 'warm explicit provider')
    check_actions(summary, events)
    check_malformed_package(ycxx, scope, env, executable)

    (scope / PACKAGE / 'rules.cc').write_text(plugin_source('reject-executable'), encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'failing explicit provider', succeeds=False)
    check_actions(summary, events, 'RulePackage', failed=1)
    check_compiler_attempts(events, f'{PACKAGE}/rules', (compiler, 'executed'))
    check_event_keys(events, 'RuleWorker', 'app', outcome='failed')
    assert not event_keys(events, 'RuleWorker'), 'explicit provider failure fell back to another worker'
    assert not event_keys(events, 'Link'), 'explicit provider failure reached the native linker'
    assert any('status 26' in diagnostic for diagnostic in summary['diagnostics']), summary
    assert executable.read_bytes() == replaced, 'explicit provider failure changed the executable'
    check_program(executable, 41)

    check_private_primitives(ycxx, scope, env)


def compiler_wrapper(path, log, compiler=None, *, label=None):
    command = (f'exec {shlex.quote(str(compiler))} "$@"' if compiler is not None
               else f"printf '%s\\n' {shlex.quote(f'{path.name}: deliberate failure')} >&2\nexit 31")
    path.write_text(f'''\
#!/bin/sh
printf '%s\\n' {shlex.quote(label or path.name)} >> {shlex.quote(str(log))}
{command}
''', encoding='utf-8')
    path.chmod(0o755)


def check_fallback_watch(ycxx, scope, env, compiler, tools, early, log):
    package = f'{PACKAGE}/rules'
    executable = scope / '.ycxx' / 'out' / 'app'
    selected, candidate = tools / 'clang++', early / 'clang++'
    pending = scope / '.ycxx' / 'watch-test-compiler'
    journal = ['c++', 'clang++']
    watch = Watch(ycxx, scope, env)
    try:
        summary, events, watched = watch.build('watch the warm fallback compiler selection')
        check_actions(summary, events)
        assert not candidate.exists() and {str(selected), str(candidate)} <= set(watched), watched

        original = selected.stat()
        compiler_wrapper(pending, log, compiler, label='clang-B')
        os.utime(pending, ns=(original.st_atime_ns, original.st_mtime_ns))
        pending.replace(selected)
        updated = selected.stat()
        assert (updated.st_size, updated.st_mtime_ns) == (original.st_size, original.st_mtime_ns)
        assert updated.st_ino != original.st_ino
        _, events, _ = watch.build('same-size and same-mtime fallback compiler replacement')
        check_compiler_attempts(events, package, (ycxx, 'failed'), (tools / 'c++', 'failed'),
                                (selected, 'executed'))
        journal.extend(('c++', 'clang-B'))
        assert log.read_text(encoding='utf-8').splitlines() == journal
        check_program(executable, 41)

        compiler_wrapper(pending, log, compiler, label='earlier')
        pending.replace(candidate)
        _, events, watched = watch.build('earlier clang++ appears on the same PATH')
        check_compiler_attempts(events, package, (ycxx, 'failed'), (tools / 'c++', 'failed'),
                                (candidate, 'executed'))
        journal.extend(('c++', 'earlier'))
        assert log.read_text(encoding='utf-8').splitlines() == journal
        assert str(candidate) in watched, watched
        check_program(executable, 41)
    finally:
        watch.close()


def check_blocked_fallback_reuses_receipt(ycxx, scope, env, tools, log, executable, warm_events):
    first = tools / 'c++'
    compiler_bytes = first.read_bytes()
    journal = log.read_bytes()
    output = executable.read_bytes()
    jobs = scope / '.ycxx' / 'jobs'
    saved = jobs.with_name('saved-jobs-directory')
    marker = b'preserve the blocking file\n'

    compiler_wrapper(first, log, label='a changed preferred candidate')
    jobs.rename(saved)
    jobs.write_bytes(marker)
    try:
        summary, events = traced_build(ycxx, scope, env, 'reuse a later compiler while job setup is blocked')
        warm = {event['key'] for event in warm_events if event.get('kind') == 'RulePackageResult'}
        current = {event['key'] for event in events if event.get('kind') == 'RulePackageResult'}
        assert warm and current - warm, (warm, current)
        assert summary['actions_executed'] == 0 and not summary['diagnostics'], summary
        assert not any(event.get('kind') == 'BuildDirectory' for event in events), events
        assert executable.read_bytes() == output and log.read_bytes() == journal
        assert jobs.read_bytes() == marker
    finally:
        jobs.unlink()
        saved.rename(jobs)
        first.write_bytes(compiler_bytes)


def check_fallback(ycxx, scope, env, compiler):
    package = scope / PACKAGE
    package_ref = f'{PACKAGE}/rules'
    (package / 'rules.cc').write_text(plugin_source('fallback-edition'), encoding='utf-8')
    (scope / 'build.ycxx').write_text(PLUGIN_IMPORT + ' as cpp\n' + REPLACEMENT_EXECUTABLE, encoding='utf-8')
    write_package(package, 'cxx()', reject_native=True)
    executable = scope / '.ycxx' / 'out' / 'app'
    log = scope / 'compiler-attempts'
    tools = scope / 'host-compilers'
    early = scope / 'earlier-host-compilers'
    tools.mkdir()
    early.mkdir()
    compiler_wrapper(tools / 'c++', log)
    compiler_wrapper(tools / 'clang++', log, compiler)
    compiler_wrapper(tools / 'g++', log, compiler)

    # This daemon is already running. Only the invoking client has this relative PATH.
    build_env = dict(env, PATH=f'{early.name}:{tools.name}')
    summary, events = traced_build(ycxx, scope, build_env, 'fallback to the first successful PATH compiler')
    check_actions(summary, events, 'RulePackage', 'RuleWorker', failed=2)
    check_compiler_attempts(events, package_ref, (ycxx, 'failed'), (tools / 'c++', 'failed'),
                            (tools / 'clang++', 'executed'))
    assert log.read_text(encoding='utf-8').splitlines() == ['c++', 'clang++']
    check_program(executable, 41)
    previous = executable.read_bytes()

    summary, events = traced_build(ycxx, scope, build_env, 'warm fallback selection')
    check_actions(summary, events)
    assert log.read_text(encoding='utf-8').splitlines() == ['c++', 'clang++'], 'warm build launched a compiler'
    assert executable.read_bytes() == previous, 'warm fallback build changed the output'
    check_blocked_fallback_reuses_receipt(ycxx, scope, build_env, tools, log, executable, events)
    check_fallback_watch(ycxx, scope, build_env, compiler, tools, early, log)

    failing_tools = scope / 'failing-compilers'
    failing_tools.mkdir()
    failed_compilers = (scope / 'c++', failing_tools / 'clang++', failing_tools / 'g++')
    for failing in failed_compilers:
        compiler_wrapper(failing, log)
    log.write_text('', encoding='utf-8')
    # The leading empty component selects c++ from the client's working directory.
    summary, events = traced_build(ycxx, scope, dict(env, PATH=f':{failing_tools.name}'),
                                   'all compilers failed after client PATH changed', succeeds=False)
    check_actions(summary, events, failed=4)
    check_compiler_attempts(events, package_ref, (ycxx, 'failed'),
                            *((failing, 'failed') for failing in failed_compilers))
    assert log.read_text(encoding='utf-8').splitlines() == [failing.name for failing in failed_compilers]
    assert summary['diagnostics'], 'compiler exhaustion must explain the failure'
    assert executable.read_bytes() == previous, 'failed fallback changed the existing output'

    for selector, pinned in [('mycc', tools / 'mycc'), (str(tools / 'absolute-compiler'), tools / 'absolute-compiler')]:
        compiler_wrapper(pinned, log)
        write_package(package, f'cxx({json.dumps(selector)})')
        log.write_text('', encoding='utf-8')
        summary, events = traced_build(ycxx, scope, build_env, f'pinned compiler failed: {selector}', succeeds=False)
        check_actions(summary, events, failed=1)
        check_compiler_attempts(events, package_ref, (pinned, 'failed'))
        assert log.read_text(encoding='utf-8').splitlines() == [pinned.name]
        assert summary['diagnostics'], 'a failed pinned compiler must explain the failure'
        assert executable.read_bytes() == previous, 'failed pinned compiler changed the existing output'


def check_superseded_compile(ycxx, scope, env, compiler):
    (scope / 'build.ycxx').write_text(PLUGIN_IMPORT + ' as cpp\n' + REPLACEMENT_EXECUTABLE, encoding='utf-8')
    package = scope / PACKAGE
    source = package / 'rules.cc'
    source.write_text(plugin_source('reject-executable'), encoding='utf-8')
    replacement = package / 'next-rules.cc'
    replacement.write_text(plugin_source('current-executable'), encoding='utf-8')
    log = scope / 'superseded-compiler-attempts'
    wrapper = scope / 'superseded-compiler'
    incoming, original, attempts, real_compiler = (
        shlex.quote(str(path)) for path in (replacement, source, log, compiler)
    )
    # The compiler starts after the old source was staged. Change the workspace
    # source on the first attempt and still successfully compile that staged copy.
    wrapper.write_text(f'''\
#!/bin/sh
if [ -f {incoming} ]; then
    /bin/mv {incoming} {original} || exit 30
    printf '%s\\n' superseded >> {attempts}
else
    printf '%s\\n' current >> {attempts}
fi
exec {real_compiler} "$@"
''', encoding='utf-8')
    wrapper.chmod(0o755)
    write_package(package, json.dumps(str(wrapper)))

    summary, events = traced_build(ycxx, scope, env, 'package changed during compilation')
    check_actions(summary, events, 'RulePackage', 'RulePackage', 'RuleWorker')
    check_compiler_attempts(events, f'{PACKAGE}/rules', (wrapper, 'executed'), (wrapper, 'executed'))
    assert log.read_text(encoding='utf-8').splitlines() == ['superseded', 'current']
    check_program(scope / '.ycxx' / 'out' / 'app', 41)

    # Change only the selected compiler after it produces a package that would
    # reject app if the coordinator admitted the superseded result.
    guard = 'if (generation == "reject-executable")\n            return 26;'
    fixture = plugin_source('replacement-compiler')
    assert fixture.count(guard) == 1
    source.write_text(fixture.replace(guard, '''\
#ifdef YCXX_TEST_OBSOLETE_COMPILER
        return 26;
#endif
'''), encoding='utf-8')
    next_compiler = wrapper.with_name('next-compiler')
    compiler_wrapper(next_compiler, log, compiler, label='current compiler')
    wrapper.write_text(f'''\
#!/bin/sh
printf '%s\\n' 'superseded compiler' >> {attempts}
{real_compiler} -DYCXX_TEST_OBSOLETE_COMPILER "$@" || exit $?
/bin/mv {shlex.quote(str(next_compiler))} {shlex.quote(str(wrapper))}
''', encoding='utf-8')
    wrapper.chmod(0o755)
    write_package(package, f'cxx({json.dumps(str(wrapper))})')
    log.write_text('', encoding='utf-8')
    summary, events = traced_build(ycxx, scope, env, 'compiler replaced before package admission')
    check_actions(summary, events, 'RulePackage', 'RulePackage', 'RuleWorker')
    check_compiler_attempts(events, f'{PACKAGE}/rules', (wrapper, 'executed'), (wrapper, 'executed'))
    assert log.read_text(encoding='utf-8').splitlines() == ['superseded compiler', 'current compiler']
    check_program(scope / '.ycxx' / 'out' / 'app', 41)


def main():
    ycxx = Path(sys.argv[1]).resolve()
    compiler = Path(sys.argv[2]).absolute()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-rule-package-') as directory,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        scope = Path(directory).resolve()
        env = env_for(runtime)
        try:
            check_package(ycxx, scope, env, compiler)
            check_fallback(ycxx, scope, env, compiler)
            check_superseded_compile(ycxx, scope, env, compiler)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
