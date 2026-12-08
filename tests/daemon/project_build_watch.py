"""A project watch rebuilds on native, planning, and generator changes (#1263)."""

from collections import deque
from contextlib import suppress
import json
import os
from pathlib import Path
from queue import Empty, Queue
import re
import signal
import subprocess
import sys
import tempfile
from threading import Thread
import time

from project_build import (
    action_keys, check_cold_actions, check_program, check_wire_action, check_wire_failure,
    env_for, prepare, run_client, tu_outcomes,
)
from runtime_dir import runtime_root
from trace_tui import Tui, plain_lines, set_size


class Watch:
    def __init__(self, ycxx, scope, env, *args, json_trace=True):
        trace = ['--trace-engine=json'] if json_trace else []
        self.process = subprocess.Popen(
            [ycxx, 'build', 'app', '--watch', *trace, *args],
            cwd=scope, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
            text=True, encoding='utf-8',
        )
        self.lines = Queue()
        self.tail = deque(maxlen=12)
        self.reader = Thread(target=self.read_stderr, daemon=True)
        self.reader.start()

    def read_stderr(self):
        try:
            for line in self.process.stderr:
                self.lines.put(line)
        finally:
            self.lines.put(None)

    def record(self, deadline):
        line = self.lines.get(timeout=max(0, deadline - time.monotonic()))
        assert line is not None, ('watch exited', self.process.poll(), list(self.tail))
        self.tail.append(line.rstrip()[-500:])
        try:
            record = json.loads(line)
        except ValueError as error:
            raise AssertionError(('watch emitted invalid JSON Lines', line)) from error
        assert isinstance(record, dict), record
        return record

    def build(self, label, *, succeeds=True):
        deadline = time.monotonic() + 25
        events = []
        summary = None
        try:
            while True:
                record = self.record(deadline)
                if 'actions_executed' in record:
                    assert summary is None, (label, 'unexpected second build', record)
                    summary = record
                elif 'kind' in record:
                    events.append(record)
                elif 'watching' in record:
                    assert summary is not None, (label, 'watch wait before build summary', record)
                    assert (summary['status'] == 0) == succeeds, (label, summary)
                    assert isinstance(record['watching'], list), record
                    return summary, events, record['watching']
                elif 'error' in record:
                    raise AssertionError((label, record))
        except Empty as error:
            raise AssertionError((label, 'watch timed out', list(self.tail))) from error

    def idle(self, label):
        deadline = time.monotonic() + 1.0
        try:
            while True:
                record = self.record(deadline)
                assert not {'build', 'actions_executed', 'error'} & record.keys(), (label, record)
                if time.monotonic() >= deadline:
                    return
        except Empty:
            pass

    def close(self):
        if self.process.poll() is None:
            self.process.send_signal(signal.SIGINT)
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=5)
        self.reader.join(timeout=5)
        self.process.stderr.close()


def replace_source(scope, relative, text):
    # Present a complete input to the daemon in one rename, with the temporary file
    # under the output directory that workspace observations ignore.
    temporary = scope / '.ycxx' / 'watch-test-input'
    temporary.write_text(text, encoding='utf-8')
    temporary.replace(scope / relative)


def check_imported_manifest_watch(ycxx, scope, env, manifest, invalid, duplicate_line, context):
    valid = (scope / manifest).read_text(encoding='utf-8')
    executable = scope / '.ycxx' / 'out' / 'app'
    previous = executable.read_bytes()
    options = dict(env, TERM='xterm-256color', NO_COLOR='')
    headline = f"{manifest}:{duplicate_line}:5: error: duplicate field 'outputs'"
    earlier = 'first assignment of this field'
    earlier_note = f'{manifest}:{duplicate_line - 1}:5: note: {earlier}'
    repair = 'keep one assignment for this field and combine the values if needed'
    assignments = invalid.splitlines()

    def has_excerpt(styled_rows, number, color, margin=''):
        source = assignments[number - 1]
        source_row = f'  {number} | {source}'
        offset = source.index('outputs')
        caret_row = ' ' * (len(str(number)) + 3) + '| ' + ' ' * offset + '^~~~~~~'
        caret_color = re.compile(rf'\x1b\[1;{color}m[^\x1b]*\^~~~~~~\x1b\[0m')
        rows = [row.removeprefix(margin).rstrip() for row in plain_lines(styled_rows)]
        return any(before == source_row and marker == caret_row and caret_color.search(styled)
                   for before, marker, styled in zip(rows, rows[1:], styled_rows[1:]))

    terminal = Tui(str(ycxx), scope, options, command=['build', 'app', '--watch'])
    try:
        assert terminal.read_until(lambda out: b'Ctrl-C to stop' in out, timeout=15), terminal.out
        replace_source(scope, manifest, invalid)
        assert terminal.read_until(lambda out: b'Build failed' in out, timeout=15), terminal.out
        colored = [b"\x1b[1;31merror\x1b[0m: duplicate field 'outputs'",
                   b'\x1b[1;36mnote\x1b[0m: ' + earlier.encode(), b'\x1b[1;32mhelp\x1b[0m: ' + repair.encode()]
        assert all(piece in terminal.out for piece in colored), terminal.out
        styled_rows = terminal.out.decode().splitlines()
        output = '\n'.join(plain_lines(styled_rows))
        assert headline in output and earlier_note in output and context in output, output
        assert has_excerpt(styled_rows, duplicate_line, '31'), output
        assert has_excerpt(styled_rows, duplicate_line - 1, '36'), output
        assert executable.read_bytes() == previous, output
        start = len(terminal.out)
        replace_source(scope, manifest, valid)
        assert terminal.read_until(lambda out: b'app is up to date' in out[start:] or b'Built app' in out[start:],
                                   timeout=15), terminal.out
    finally:
        with suppress(ProcessLookupError):
            os.kill(terminal.pid, signal.SIGINT)
        status, cooked = terminal.wait()
        os.close(terminal.fd)
        if (scope / manifest).read_text(encoding='utf-8') != valid:
            replace_source(scope, manifest, valid)
    interrupted = os.WIFSIGNALED(status) and os.WTERMSIG(status) == signal.SIGINT
    exited = os.WIFEXITED(status) and os.WEXITSTATUS(status) in (0, 1)
    assert cooked and (interrupted or exited), (status, cooked)

    browser = Tui(str(ycxx), scope, options, size=(46, 360),
                  command=['build', 'app', '--watch', '--trace-engine=interactive'])

    def request_ready(out, build):
        return out.endswith(b'\x1b[?25l') and any(
            f'request({build}' in row and any(state in row for state in (') executed', ') reused', ') failed'))
            for row in plain_lines(Tui.frame_of(out)))

    def detail_rows(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        return [row.strip() for row in plain_lines(pane)]

    def request_succeeded(out, build):
        rows = detail_rows(out)
        return (out.endswith(b'\x1b[?25l') and 'request' in rows and any(row.startswith(build) for row in rows)
                and any(row.startswith(('Built app (', 'app is up to date (')) for row in rows))

    def watch_ready(out):
        return request_succeeded(out, 'build 1') and any(re.fullmatch(r'watching [1-9]\d* files:', row)
                                                       for row in detail_rows(out))

    def detail_page(out):
        if out.endswith(b'\x1b[?25l'):
            for row in detail_rows(out):
                if match := re.match(r'(\d+)–(\d+) of (\d+)\s+J/K', row):
                    return tuple(map(int, match.groups()))
        return None

    def request_report(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        rows = [row.strip() for row in plain_lines(pane)]
        return (out.endswith(b'\x1b[?25l') and 'request' in rows and any(row.startswith('build 2,') for row in rows)
                and any(headline in row and '\x1b[1;31m' in row for row in pane)
                and has_excerpt(pane, duplicate_line, '31', ' ')
                and has_excerpt(pane, duplicate_line - 1, '36', ' ')
                and any(earlier_note in row and '\x1b[1;36m' in row for row in pane)
                and any(repair in row and '\x1b[1;32m' in row for row in pane)
                and any(context in row for row in rows))

    try:
        assert browser.read_until(lambda out: request_ready(out, 'build 1)'), timeout=15), plain_lines(browser.last_frame())
        browser.send(b'g')
        assert browser.read_until(watch_ready, timeout=15), plain_lines(browser.last_frame())
        # The toolchain search paths can put the manifest past the first page of the watch list.
        while not any(row.endswith(manifest) for row in detail_rows(browser.out)):
            window = detail_page(browser.out)
            assert window is not None and window[1] < window[2], plain_lines(browser.last_frame())
            browser.send(b']')
            assert browser.read_until(lambda out: (page := detail_page(out)) is not None and page[0] > window[0],
                                      timeout=5), plain_lines(browser.last_frame())
        browser.send(b'{')
        assert browser.read_until(watch_ready, timeout=5), plain_lines(browser.last_frame())
        replace_source(scope, manifest, invalid)
        assert browser.read_until(lambda out: request_ready(out, 'build 2,'), timeout=15), plain_lines(browser.last_frame())
        browser.send(b'g')
        assert browser.read_until(request_report, timeout=15), plain_lines(browser.last_frame())
        assert executable.read_bytes() == previous
        replace_source(scope, manifest, valid)
        assert browser.read_until(lambda out: request_ready(out, 'build 3,'), timeout=15), plain_lines(browser.last_frame())
        browser.send(b'g')
        assert browser.read_until(lambda out: request_succeeded(out, 'build 3,'), timeout=15), plain_lines(browser.last_frame())
    finally:
        browser.send(b'q')
        status, cooked = browser.wait()
        os.close(browser.fd)
        if (scope / manifest).read_text(encoding='utf-8') != valid:
            replace_source(scope, manifest, valid)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)


def check_watch(scope, watch):
    executable = scope / '.ycxx' / 'out' / 'app'
    manifest = (scope / 'build.ycxx').read_text(encoding='utf-8')
    summary, events, watched = watch.build('initial build')
    check_cold_actions(summary, events)
    watched_names = {Path(path).name for path in watched}
    assert {'build.ycxx', 'schema.txt', 'main.cc'} <= watched_names, watched
    check_program(executable, 17)
    installed_at = executable.stat().st_mtime_ns
    (scope / 'unrelated' / 'scratch.txt').write_text('ignored\n', encoding='utf-8')
    watch.idle('unrelated file and artifact publication')
    assert executable.stat().st_mtime_ns == installed_at, 'idle watch replaced the executable'

    replace_source(scope, 'core.cc', 'int core() { return 4; }\n')
    summary, events, _ = watch.build('ordinary source edit')
    assert summary['actions_executed'] == 0, summary
    assert 'executed' in tu_outcomes(events, 'core.cc'), 'ordinary source was not recompiled'
    check_program(executable, 19)
    watch.idle('ordinary source edit was observed once without an inspection cache')

    replace_source(scope, 'include/config.h', '#define CONFIG 13\n')
    summary, events, _ = watch.build('new earlier header')
    assert summary['actions_executed'] == 0, summary
    assert 'executed' in tu_outcomes(events, 'main.cc'), 'new earlier header did not invalidate main.cc'
    check_program(executable, 29)

    replace_source(scope, 'schema.txt', '11\n')
    summary, events, _ = watch.build('generator input edit')
    check_wire_action(summary, events)
    assert 'executed' in tu_outcomes(events, 'wire.cc'), 'changed generator output was not recompiled'
    assert 'executed' not in tu_outcomes(events, 'main.cc'), 'unchanged generated header rebuilt main.cc'
    check_program(executable, 33)

    replace_source(scope, 'build.ycxx', manifest.replace('["include", "fallback"]', '["fallback", "include"]'))
    summary, events, _ = watch.build('build definition edit')
    assert summary['actions_executed'] == 1, summary
    assert action_keys(events, 'RuleWorker') == ['core'], events
    check_program(executable, 23)

    fixed = (scope / 'build.ycxx').read_text(encoding='utf-8')
    previous = executable.read_bytes()
    replace_source(scope, 'build.ycxx', fixed.replace('    deps = ["core"]',
                                                     '    deps = ["core"]\n    deps = []'))
    summary, events, _ = watch.build('duplicate field in edited build definition', succeeds=False)
    [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
    [diagnostic] = summary['diagnostics']
    assert event['errors'] == diagnostic and event['outcome'] == 'failed', event
    assert ("error: duplicate field 'deps'" in diagnostic and 'note: first assignment' in diagnostic
            and 'deps = []' in diagnostic and 'deps = ["core"]' in diagnostic), diagnostic
    assert executable.read_bytes() == previous, 'malformed manifest replaced the previous executable'
    replace_source(scope, 'build.ycxx', fixed)
    watch.build('recover after repairing the build definition')
    check_program(executable, 23)

    replace_source(scope, 'build.ycxx', fixed.replace('    deps =', '    dpes ='))
    summary, events, watched = watch.build('unknown field in edited build definition', succeeds=False)
    [event] = [event for event in events if event.get('kind') == 'ProjectPlan']
    [diagnostic] = summary['diagnostics']
    line = fixed[:fixed.index('    deps =')].count('\n') + 1
    assert event['errors'] == diagnostic and event['span'] == {
        'file': 'build.ycxx', 'line': line, 'column': 5, 'end_line': line, 'end_column': 9,
    }, event
    assert "error: unknown field 'dpes' for cpp.executable" in diagnostic and "did you mean 'deps'?" in diagnostic
    assert str(scope / 'build.ycxx') in watched and executable.read_bytes() == previous, watched
    check_program(executable, 23)
    replace_source(scope, 'build.ycxx', fixed)
    watch.build('recover after repairing the unknown field')

    replace_source(scope, 'modules/extra.cc', 'int extra() { return 42; }\n')
    summary, events, _ = watch.build('new match in an initially empty glob')
    assert summary['actions_executed'] == 0, summary
    assert 'executed' in tu_outcomes(events, 'extra.cc'), 'new glob match was not compiled'
    check_program(executable, 23)

    previous = executable.read_bytes()
    replace_source(scope, 'schema.txt', 'rejected\n')
    summary, events, _ = watch.build('generator failure', succeeds=False)
    check_wire_failure(summary, events, 7, 'exited with status 7', 'note: tool stderr: "schema rejected"')
    assert executable.read_bytes() == previous, 'failed watch build replaced the previous executable'
    check_program(executable, 23)

    replace_source(scope, 'schema.txt', 'alias\n')
    summary, events, watched = watch.build('generator writes two names for one file', succeeds=False)
    check_wire_failure(summary, events, 1, 'could not collect required output \'header\' ("wire.h")',
                       'note: the same file also supplies output \'source\' ("wire.cc")',
                       'help: make the tool write each declared output to a separate regular file',
                       line=6, output='wire.h')
    assert str(scope / 'schema.txt') in watched and executable.read_bytes() == previous, watched

    replace_source(scope, 'schema.txt', '17\n')
    summary, events, _ = watch.build('recover after generator failure')
    check_wire_action(summary, events)
    check_program(executable, 29)
    watch.idle('successful recovery and artifact publication')


def check_plain_watch(ycxx, scope, env):
    watch = Watch(ycxx, scope, env, json_trace=False)

    def next_message():
        while (line := watch.lines.get(timeout=25)).startswith('Watching '):
            pass
        return line

    def failure_report():
        lines = [next_message()]
        while not lines[-1].startswith('Build failed · app ('):
            lines.append(watch.lines.get(timeout=10))
        failure = lines.pop()
        assert 'previous executable available at' in failure, failure
        return ''.join(lines)

    try:
        first = watch.lines.get(timeout=25)
        idle = watch.lines.get(timeout=10)
        assert first.startswith('app is up to date (') and idle.startswith('Watching '), (first, idle)
        assert ' files | Ctrl-C to stop' in idle and '\x1b' not in first + idle, (first, idle)

        manifest = (scope / 'build.ycxx').read_text(encoding='utf-8')
        field = '    deps = ["core"]'
        replace_source(scope, 'build.ycxx', manifest.replace(field, field + '\n    deps = []'))
        diagnostic = failure_report()
        assert "error: duplicate field 'deps'" in diagnostic and '\x1b' not in diagnostic, diagnostic
        assert 'note: first assignment' in diagnostic and 'help: keep one assignment' in diagnostic, diagnostic
        assert 'deps = []' in diagnostic and 'deps = ["core"]' in diagnostic, diagnostic
        replace_source(scope, 'build.ycxx', manifest)
        rebuilt = next_message()
        assert rebuilt.startswith(('app is up to date (', 'Built app (')), rebuilt

        replace_source(scope, 'build.ycxx', manifest.replace('    deps =', '    dpes ='))
        diagnostic = failure_report()
        assert "error: unknown field 'dpes' for cpp.executable" in diagnostic and '\x1b' not in diagnostic, diagnostic
        assert '    dpes = ["core"]' in diagnostic and "help: did you mean 'deps'?" in diagnostic, diagnostic
        replace_source(scope, 'build.ycxx', manifest)
        rebuilt = next_message()
        assert rebuilt.startswith(('app is up to date (', 'Built app (')), rebuilt

        replace_source(scope, 'schema.txt', 'rejected\n')
        # The failed action's diagnostic spans several lines; the generator's stderr is a note.
        diagnostic = failure_report()
        assert 'schema rejected' in diagnostic, diagnostic
        replace_source(scope, 'schema.txt', '17\n')
        rebuilt = next_message()
        assert rebuilt.startswith(('app is up to date (', 'Built app (')), rebuilt
    finally:
        watch.close()


def check_colored_unknown_field_watch(ycxx, scope, env):
    manifest = scope / 'build.ycxx'
    valid = manifest.read_text(encoding='utf-8')
    changed = valid.replace('    deps =', '    dpes =')
    assert changed != valid
    executable = scope / '.ycxx' / 'out' / 'app'
    terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''),
                   command=['build', 'app', '--watch'])
    try:
        assert terminal.read_until(lambda out: b'Ctrl-C to stop' in out, timeout=15), terminal.out
        previous = executable.read_bytes()
        replace_source(scope, 'build.ycxx', changed)
        assert terminal.read_until(lambda out: b'Build failed' in out, timeout=15), terminal.out
        assert b"\x1b[1;31merror\x1b[0m: unknown field 'dpes' for cpp.executable" in terminal.out, terminal.out
        assert b'\x1b[1;31m^~~~\x1b[0m' in terminal.out, terminal.out
        assert b"\x1b[1;32mhelp\x1b[0m: did you mean 'deps'?" in terminal.out, terminal.out
        assert executable.read_bytes() == previous
        start = len(terminal.out)
        replace_source(scope, 'build.ycxx', valid)
        assert terminal.read_until(lambda out: b'app is up to date' in out[start:] or b'Built app' in out[start:],
                                   timeout=15), terminal.out
    finally:
        with suppress(ProcessLookupError):
            os.kill(terminal.pid, signal.SIGINT)
        status, cooked = terminal.wait()
        os.close(terminal.fd)
        if manifest.read_text(encoding='utf-8') != valid:
            replace_source(scope, 'build.ycxx', valid)
    interrupted = os.WIFSIGNALED(status) and os.WTERMSIG(status) == signal.SIGINT
    exited = os.WIFEXITED(status) and os.WEXITSTATUS(status) in (0, 1)
    assert cooked and (interrupted or exited), (status, cooked)


def check_interactive_watch_diagnostics(ycxx, env):
    with tempfile.TemporaryDirectory(prefix='ycxx-project-watch-report-') as workspace:
        scope = Path(workspace).resolve()
        sources = '    sources = ["main.cpp", artifact("notice", "source")]'
        tool_stderr = 'generator prepared source'
        tool = f'printf "%s\\n" "{tool_stderr}" >&2\nprintf "%s\\n" "int generated() {{ return 0; }}" > "$1"'
        manifest = f'''\
cpp.executable "app" {{
{sources}
}}
generate "notice" {{
    tool = "/bin/sh"
    args = ["-c", {json.dumps(tool)}, "notice", output("source")]
    outputs = {{ source = "notice.cpp" }}
}}
'''
        source = 'int main() { return 0; }\n'
        (scope / 'build.ycxx').write_text(manifest)
        (scope / 'main.cpp').write_text(source)
        terminal = Tui(str(ycxx), scope, dict(env, TERM='xterm-256color', NO_COLOR=''), size=(44, 250),
                       command=['build', 'app', '--watch', '--trace-engine=interactive'])

        def shows_report(out, cell, text, color, request=None):
            if not out.endswith(b'\x1b[?25l'):
                return False
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            rows = [row.strip() for row in plain_lines(pane)]
            return (cell in rows and (request is None or any(row.startswith(request) for row in rows))
                    and any(text in row and (color is None or f'\x1b[1;{color}m' in styled)
                            for row, styled in zip(rows, pane)))

        def shows_success(out, request):
            return (shows_report(out, 'request', 'watching ', None, request)
                    and (shows_report(out, 'request', 'Built app (', None, request)
                         or shows_report(out, 'request', 'app is up to date (', None, request)))

        def request_closed(out, request):
            return out.endswith(b'\x1b[?25l') and any(
                f'request({request}' in row and (') executed' in row or ') reused' in row)
                for row in plain_lines(Tui.frame_of(out)))

        try:
            assert terminal.read_until(lambda out: request_closed(out, 'build 1)'), timeout=15)
            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_success(out, 'build 1'), timeout=15), plain_lines(terminal.last_frame())
            [tool_row] = [pane for row in terminal.last_frame() if tool_stderr in (pane := row.partition('│')[2])]
            assert '\x1b[1;31m' not in tool_row, tool_row
            bad = manifest.replace(sources, sources + '\n    sources = []')
            replace_source(scope, 'build.ycxx', bad)
            headline = "build.ycxx:3:5: error: duplicate field 'sources'"

            def shows_request_summary(out):
                return any('request(build 2, after' in row and '(error below: ' + headline + ')' in row
                           for row in plain_lines(Tui.frame_of(out)))

            assert terminal.read_until(shows_request_summary, timeout=15), plain_lines(terminal.last_frame())
            terminal.send(b'g')
            for cell in ('request', 'ProjectPlan'):
                assert terminal.read_until(lambda out: shows_report(out, cell, headline, '31'), timeout=15), \
                    plain_lines(terminal.last_frame())
                assert terminal.read_until(lambda out: shows_report(out, cell, '^~~~~~~', '31'), timeout=15)
                assert terminal.read_until(lambda out: shows_report(out, cell, 'first assignment of this field', '36'), timeout=15)
                assert terminal.read_until(lambda out: shows_report(out, cell, 'keep one assignment', '32'), timeout=15)
                if cell == 'request':
                    terminal.send(b'x')

            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_report(out, 'request', headline, '31'), timeout=15)
            set_size(terminal.fd, 44, 175)

            def wraps_colored_help(out):
                if not out.endswith(b'\x1b[?25l'):
                    return False
                pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
                text = 'help: keep one assignment for this field and combine the values if needed'
                return any('\x1b[1;32m' in first and '\x1b[1;32m' in second
                           and ' '.join(line.strip() for line in plain_lines((first, second))) == text
                           for first, second in zip(pane, pane[1:]))

            assert terminal.read_until(wraps_colored_help, timeout=15), plain_lines(terminal.last_frame())
            set_size(terminal.fd, 44, 250)
            replace_source(scope, 'build.ycxx', manifest)
            assert terminal.read_until(lambda out: request_closed(out, 'build 3,'), timeout=15)
            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_success(out, 'build 3,'), timeout=15)

            replace_source(scope, 'main.cpp', 'int main() { return missing; }\n')
            assert terminal.read_until(lambda out: request_closed(out, 'build 4,'), timeout=15)
            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_report(out, 'request', 'error:', '31', 'build 4,'), timeout=15), \
                plain_lines(terminal.last_frame())
            assert terminal.read_until(lambda out: shows_report(out, 'request', 'int main() { return missing; }',
                                                                 None, 'build 4,'), timeout=15)
            replace_source(scope, 'main.cpp', source)
            assert terminal.read_until(lambda out: request_closed(out, 'build 5,'), timeout=15)
            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_success(out, 'build 5,'), timeout=15)

            executable = scope / '.ycxx' / 'out' / 'app'
            previous = executable.read_bytes()
            replace_source(scope, 'build.ycxx', manifest.replace('    sources =', '    soruces ='))
            assert terminal.read_until(lambda out: request_closed(out, 'build 6,'), timeout=15)
            terminal.send(b'g')
            unknown = "build.ycxx:2:5: error: unknown field 'soruces' for cpp.executable"
            assert terminal.read_until(lambda out: shows_report(out, 'request', unknown, '31', 'build 6,'), timeout=15)
            terminal.send(b'x')
            assert terminal.read_until(lambda out: shows_report(out, 'ProjectPlan', unknown, '31'), timeout=15)
            assert terminal.read_until(lambda out: shows_report(out, 'ProjectPlan', '^~~~~~~', '31'), timeout=15)
            assert terminal.read_until(lambda out: shows_report(out, 'ProjectPlan', "did you mean 'sources'?", '32'), timeout=15)
            assert executable.read_bytes() == previous
            check_program(executable, 0)
            replace_source(scope, 'build.ycxx', manifest)
            assert terminal.read_until(lambda out: request_closed(out, 'build 7,'), timeout=15)
            terminal.send(b'g')
            assert terminal.read_until(lambda out: shows_success(out, 'build 7,'), timeout=15)
        finally:
            terminal.send(b'q')
            status, cooked = terminal.wait()
            os.close(terminal.fd)
            run_client(ycxx, scope, env, 'ctl', 'shutdown')
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-project-watch-') as workspace,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        scope = Path(workspace).resolve()
        prepare(scope)
        # A regular file blocks snapshot storage irrespective of test user permissions.
        rules_cache = scope / '.ycxx' / 'rules'
        rules_cache.write_text('inspection cache unavailable\n', encoding='utf-8')
        (scope / 'modules').mkdir()
        (scope / 'unrelated').mkdir()
        manifest = scope / 'build.ycxx'
        manifest.write_text(
            manifest.read_text(encoding='utf-8').replace('["core.cc"]', '["core.cc", glob("modules/*.cc")]'),
            encoding='utf-8',
        )
        env = env_for(runtime)
        try:
            watch = Watch(ycxx, scope, env)
            try:
                check_watch(scope, watch)
                assert rules_cache.read_text(encoding='utf-8') == 'inspection cache unavailable\n'
            finally:
                watch.close()
            check_plain_watch(ycxx, scope, env)
            check_colored_unknown_field_watch(ycxx, scope, env)
            check_interactive_watch_diagnostics(ycxx, env)
        finally:
            subprocess.run([ycxx, 'ctl', 'shutdown'], cwd=scope, env=env, capture_output=True, timeout=10)


if __name__ == '__main__':
    main()
