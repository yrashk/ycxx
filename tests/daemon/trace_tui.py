#!/usr/bin/env python3
"""The interactive trace browser on a real terminal (#635): `ycxx cxx --trace-engine=interactive`
under a pseudo-terminal.

    tests/daemon/trace_tui.py <ycxx>

- It opens at once and fills in while the build runs (#939): its first frame is drawn before the
  build ends, and once it ends the status line says so.
- It turns SGR mouse reports on (1000, 1002, 1006) and autowrap off, and back on `q`.
- A click on a tab, sent as the terminal would send it, switches the view; a drag moves the
  divider.
- Keys that arrive together are drawn as one frame, and a frame sends only the lines that changed
  (#1713).
- A resize redraws at the new width.
- Copying (#636): `y` and a drag over rows put the text on the clipboard through OSC 52 and the
  local command (`YCXX_CLIPBOARD`, here a file).
- A fatal signal (SIGTERM, SIGABRT) gives the terminal back: mouse reports off, the main screen,
  cooked mode; then the process dies of that signal.

The model behind the frames is unit-tested (`unit.trace`); this checks the terminal around it.
"""
import base64, fcntl, json, os, re, select, signal, struct, subprocess, sys, tempfile, termios, time
from pathlib import Path

from diagnostics import (EXPLICIT_TEMPLATE_DECLARATION, EXPLICIT_TEMPLATE_USE,
                         MEMBER_CONSTRAINT_CALL, MEMBER_CONSTRAINT_HEADER,
                         MISSING_CLASS_SEMICOLON, MISSING_MACRO_SEMICOLON, OWNERSHIP_CONTROL_CASES,
                         OWNERSHIP_CONTROL_FLAGS, OWNERSHIP_EXIT_CASES, POLICIES_INCLUDE, POLICY_BUDGET,
                         POLICY_BUDGET_LOOP, POLICY_BUDGET_UNCAPPED_CALL, POLICY_BUDGET_UNCAPPED_DECLARATION,
                         POLICY_EFFECT_CALLS, POLICY_EFFECT_CALL_DECLARATIONS, POLICY_EFFECT_CALL_GUIDE,
                         budget_control_reports, ownership_control_source, terminal)
from diagnostics import ownership_variant_cases
from process import Env

failures = []


def check(ok, what):
    if not ok:
        failures.append(what)
        print(f'FAILED: {what}', file=sys.stderr)


SOURCE = 'int square(int x) { return x * x; }\nint main() { return square(3) - 9; }\n'
# An object for the first target on any host: a host may have no default target (arm64 Linux) or
# no linker for it, and the trace would then be empty.
COMPILE = ['--target=arm64-apple-darwin', '-c']
SGR = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]')


def set_size(fd, rows, cols):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))


class Tui:
    """ycxx under a pty. The pty's session leader is a small parent that runs ycxx as its child, then
    writes how it ended and the terminal's modes then (`DONE status=… icanon=… echo=…`): a slave
    read by anyone else after the leader exits is revoked on macOS."""

    def __init__(self, ycxx, scope, env, source='a.cpp', size=(30, 120), options=(), command=None):
        if command is None:
            command = ['cxx', '--trace-engine=interactive', *COMPILE, *options, source, '-o', 'a.o']
        self.fd, slave = os.openpty()
        set_size(self.fd, *size)
        r, w = os.pipe()
        leader = os.fork()
        if leader == 0:
            os.close(self.fd)
            os.close(r)
            os.setsid()
            fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
            for n in (0, 1, 2):
                os.dup2(slave, n)
            child = os.fork()
            if child == 0:
                os.chdir(scope)
                os.execve(ycxx, [ycxx, *command], env)
            os.write(w, str(child).encode())
            os.close(w)
            _, status = os.waitpid(child, 0)
            a = termios.tcgetattr(0)
            os.write(1, f'\r\nDONE status={status} icanon={int(bool(a[3] & termios.ICANON))} echo={int(bool(a[3] & termios.ECHO))}\r\n'.encode())
            os._exit(0)
        os.close(slave)
        os.close(w)
        self.leader = leader
        self.pid = int(os.read(r, 32))
        os.close(r)
        self.out = b''

    def read_until(self, pred, timeout=120):
        end = time.time() + timeout
        while time.time() < end:
            if pred(self.out):
                return True
            r, _, _ = select.select([self.fd], [], [], 0.2)
            if r:
                try:
                    chunk = os.read(self.fd, 65536)
                except OSError:
                    return pred(self.out)
                if not chunk:
                    return pred(self.out)
                self.out += chunk
        return pred(self.out)

    def send(self, data):
        os.write(self.fd, data)

    @staticmethod
    def frame_of(out):
        # Lines are drawn at their rows (`ESC [ row ; 1 H`), after the first frame only those that
        # changed (#1713): the screen holds each row's last line. The cursor's place (at column 1
        # it looks like a row's) and OSC 52 are no lines.
        text = out.decode('utf-8', 'replace')
        text = re.sub(r'\x1b\]52;[^\x07]*\x07', '', text)
        text = re.sub(r'\x1b\[\d+;\d+H\x1b\[\?25h|\x1b\[\?25l', '', text)
        parts = re.split(r'\x1b\[(\d+);1H', text)
        screen = dict(zip((int(r) for r in parts[1::2]), parts[2::2]))
        return [screen[r] for r in sorted(screen)]

    def last_frame(self):
        return Tui.frame_of(self.out)

    def wait(self, timeout=30):
        """ycxx's wait status, and whether the terminal was in cooked mode (ICANON and ECHO) after."""
        done = re.compile(rb'DONE status=(\d+) icanon=(\d) echo=(\d)')
        ok = self.read_until(lambda o: done.search(o) is not None, timeout)
        os.waitpid(self.leader, 0) if ok else os.kill(self.leader, signal.SIGKILL)
        m = done.search(self.out)
        if not m:
            return -1, False
        return int(m[1]), m[2] == b'1' and m[3] == b'1'


def reused_source_configuration(ycxx):
    """A fully reused Build shows the effective source mode without opening a child (#4613)."""
    world = Env(ycxx)
    try:
        unit = world.scope.resolve() / 'mode.cpp'
        unit.write_text('int sample(void) { return 3; }\n')
        for language, standard, profile, fails in (('C', 'c23', 'spec', False),
                                                    ('C++', 'c++26', 'gcc', False),
                                                    ('C', 'c23', 'clang', True)):
            if fails:
                unit.write_text('int sample(void) { return undeclared_mode_value; }\n')
            selection = ['-x', 'c'] if language == 'C' else []
            args = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', f'-fcompat={profile}',
                    *selection, str(unit)]
            status, stdout, report = world.cxx(args, world.scope, world.daemon)
            assert status == int(fails) and not stdout and (b'undeclared_mode_value' in report) == fails, report
            expected = [f'source 1 "{unit}"', f'language {language}', f'standard {standard}',
                        f'compatibility {profile}']

            def selected(output):
                if b'the build has ended' not in output:
                    return False
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]
                return ('Build' in rows and '○ reused' in rows
                        and any(rows[i:i + len(expected)] == expected for i in range(len(rows)))
                        and any('undeclared_mode_value' in row for row in rows) == fails)

            trace = Tui(ycxx, world.scope, dict(world.daemon, TERM='xterm-256color', NO_COLOR=''), size=(45, 400),
                        command=['cxx', '--trace-engine=interactive', *args])
            try:
                assert trace.read_until(selected, timeout=15), (expected, plain_lines(trace.last_frame()))
            finally:
                trace.send(b'q')
                status, cooked = trace.wait()
                os.close(trace.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == int(fails) and cooked, (status, cooked)
    finally:
        world.close()


def resident_failure_summary(ycxx):
    world = Env(ycxx)
    try:
        scope = world.scope.resolve()
        (scope / 'seed.cpp').write_text('int good() { return 0; }\n')
        (scope / 'resident.cpp').write_text('int f() { return unknown; }\n')
        options = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only']
        assert world.cxx([*options, 'seed.cpp'], scope, world.daemon)[0] == 0
        terminal = Tui(ycxx, scope, dict(world.daemon, TERM='xterm-256color', NO_COLOR=''),
                       size=(36, 360), command=['ctl', 'trace', '--interactive'])
        cause = "resident.cpp:1:18: error: use of undeclared identifier 'unknown'"

        def request_shows_cause(out):
            tree = [row.partition('│')[0] for row in Tui.frame_of(out)]
            return any('request(' in plain and '(error below: ' + cause + ')' in plain and '\x1b[1;31m' in row
                       for plain, row in zip(plain_lines(tree), tree))

        def selected_source_report(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            rows = [row.strip() for row in plain_lines(pane)]
            return ('TuFront' in rows and any(cause in row and '\x1b[1;31m' in row for row in pane)
                    and any('1 | int f() { return unknown; }' in row for row in rows))

        try:
            assert terminal.read_until(lambda out: b'ycxx trace' in out and b'daemon of' in out, timeout=15)
            status, _, report = world.cxx([*options, 'resident.cpp'], scope, world.daemon)
            assert status == 1 and cause in report.decode(), report
            assert terminal.read_until(request_shows_cause, timeout=15), plain_lines(terminal.last_frame())
            terminal.send(b'x')
            assert terminal.read_until(selected_source_report, timeout=15), plain_lines(terminal.last_frame())
        finally:
            terminal.send(b'q')
            status, cooked = terminal.wait()
            os.close(terminal.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)
    finally:
        world.close()


def plain_lines(frame):
    return [SGR.sub('', l) for l in frame]


def required_daemon_failure_pane(ycxx):
    from diagnostics import terminal

    world = Env(ycxx)
    try:
        scope = world.scope.resolve()
        (scope / 'daemon.cpp').write_text('int value;\n')
        runtime = scope / 'runtime-\nfile'
        runtime.write_text('this path is occupied\n')
        settings = dict(YCXX_RUNTIME_DIR=str(runtime), YCXX_DAEMON='on')
        invalid = dict(world.base, **settings)
        flags = ['--target=x86_64-pc-linux-gnu', '-ffreestanding', '-fsyntax-only', 'daemon.cpp']
        required = ['--daemon=require', *flags]
        shown_runtime = str(runtime).replace('\n', r'\u{a}')
        cause = f'cannot use the required compilation daemon ({shown_runtime} is not a directory)'
        note = 'requiring the daemon disables the local compiler fallback'
        help_text = 'fix the daemon setup or pass --no-daemon if local compilation is acceptable'
        expected = f'ycxx: error: {cause}\nnote: {note}\nhelp: {help_text}\n'.encode()

        assert world.cxx(required, scope, invalid) == (2, b'', expected)
        assert world.cxx(['-fdiagnostics-plain-output', *required], scope, invalid) == (
            2, b'', f'ycxx: error: {cause}\n'.encode())
        status, out, data = world.cxx(['--trace-engine=json', *required], scope, invalid)
        assert status == 2 and not out and json.loads(data) == {'error': expected.decode()}, data
        assert world.cxx(flags, scope, invalid) == (0, b'', b'')
        assert world.cxx(['--no-daemon', *required], scope, invalid) == (0, b'', b'')

        status, styled = terminal(world, required, **settings)
        assert status == 2 and re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == expected, styled
        browser = Tui(ycxx, scope, dict(invalid, TERM='xterm-256color', NO_COLOR=''), size=(33, 360),
                      command=['cxx', '--trace-engine=interactive', *required])

        def selected_failure(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            if 'DaemonConnection' not in [row.strip() for row in plain_lines(pane)]:
                return False
            for color, text in ((31, cause), (36, note), (32, help_text)):
                painted = re.compile(rf'^(?:\x1b\[0m)? \x1b\[1;{color}m([^\x1b]*)\x1b\[0m')
                combined = ''.join(match.group(1) if (match := painted.match(row)) else '\n' for row in pane)
                if text not in combined:
                    return False
            return True

        try:
            assert browser.read_until(lambda output: b'the build has ended' in output, timeout=15)
            browser.send(b'x')
            assert browser.read_until(selected_failure, timeout=15), plain_lines(browser.last_frame())
        finally:
            browser.send(b'q')
            status, cooked = browser.wait()
            os.close(browser.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 2 and cooked, (status, cooked)
        _, separator, tail = browser.out.rpartition(b'\x1b[?1049l')
        assert separator and tail.count(styled.replace(b'\n', b'\r\n')) == 1, tail
    finally:
        world.close()


def compiler_warning_events(ycxx):
    world = Env(ycxx)
    try:
        unit = world.scope / 'tiny.cpp'
        unit.write_text('constexpr float tiny = 0x1p-150f;\n')
        args = ('-fcompat=gcc', '-ffreestanding', '-fsyntax-only', unit.name)
        status, out, plain = world.cxx(args, world.scope, world.cold)
        assert status == 0 and not out and b'rounds to zero' in plain, plain
        report = plain.decode()
        heading, excerpt, marker, help_line, reference = [line.strip() for line in report.splitlines()]

        for execution, outcome in ((world.cold, 'executed'), (world.daemon, 'executed'), (world.daemon, 'reused')):
            status, out, stream = world.cxx(('--trace-engine=json', *args), world.scope, execution)
            records = [json.loads(line) for line in stream.splitlines()]
            [build] = [record for record in records if record.get('kind') == 'Build']
            [final] = [record for record in records if 'exit_status' in record]
            assert status == final['exit_status'] == 0 and not out, records
            assert build['outcome'] == outcome and build['warnings'] == final['diagnostics'] == report, records
            assert all('errors' not in record and 'error_here' not in record for record in records), records
            if outcome == 'executed':
                [front] = [record for record in records if record.get('kind') == 'TuFront']
                assert front['outcome'] == 'executed' and front['warnings'] == report, front

        for settings, expected in (({'YCXX_NO_DAEMON': '1'}, [('Build', 'executed'), ('TuFront', 'executed')]),
                                   ({}, [('Build', 'reused')])):
            status, styled = terminal(world, ('--trace-engine=stream', *args), **settings)
            marker_sgr = '\x1b[1;33m (warnings)\x1b[0m'
            actual = []
            for row in styled.decode().splitlines():
                if marker_sgr in row:
                    [plain_row] = plain_lines([row])
                    name, _, result = plain_row.partition('(tiny.cpp')
                    kind = name.split()[-1]
                    outcome = result.split(')', 1)[1].split()[0]
                    actual.append((kind, outcome))
            assert status == 0 and actual == expected and b'error here' not in styled, styled

        for flags, status_code in ((('-Wno-overflow',), 0), (('-Werror',), 1)):
            status, out, stream = world.cxx(('--trace-engine=json', *flags, *args), world.scope, world.daemon)
            records = [json.loads(line) for line in stream.splitlines()]
            assert status == status_code and not out and all('warnings' not in record for record in records), records
            [final] = [record for record in records if 'exit_status' in record]
            if status_code:
                [origin] = [record for record in records if record.get('error_here')]
                assert final['diagnostics'] == origin['errors'] and ': error: floating-point literal' in origin['errors'], records
            else:
                assert not final['diagnostics'] and all('errors' not in record for record in records), records

        def selected_warning(output, kind, outcome):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            rows = [row.strip() for row in plain_lines(pane)]
            return (kind in rows and outcome in rows and 'warnings' in rows and reference in rows
                    and any(rows[i:i + 3] == [heading, excerpt, marker]
                            and '\x1b[1;33m' in pane[i] and '\x1b[1;33m' in pane[i + 2]
                            for i in range(len(rows) - 2))
                    and any(help_line in row and '\x1b[1;32m' in row for row in pane))

        trace = Tui(ycxx, world.scope, dict(world.cold, TERM='xterm-256color', NO_COLOR=''), size=(45, 400),
                    command=['cxx', '--trace-engine=interactive', *args])
        try:
            assert trace.read_until(lambda out: b'the build has ended' in out and
                                    selected_warning(out, 'Build', '● executed'), timeout=15)
            unfolded = [row.partition('│')[0] for row in Tui.frame_of(trace.out)]
            rows = plain_lines(unfolded)
            build = next(i for i, row in enumerate(rows) if 'Build(tiny.cpp' in row)
            front = next(i for i, row in enumerate(rows) if 'TuFront(tiny.cpp)' in row)
            assert front > build
            trace.send(b'\x1b[B' * (front - build))
            assert trace.read_until(lambda out: selected_warning(out, 'TuFront', '● executed'),
                                    timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)

        reused = Tui(ycxx, world.scope, dict(world.daemon, TERM='xterm-256color', NO_COLOR=''), size=(45, 400),
                     command=['cxx', '--trace-engine=interactive', *args])
        try:
            assert reused.read_until(lambda out: b'the build has ended' in out and
                                     selected_warning(out, 'Build', '○ reused'),
                                     timeout=15), plain_lines(reused.last_frame())
        finally:
            reused.send(b'q')
            status, cooked = reused.wait()
            os.close(reused.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, (status, cooked)

        unit.write_text('constexpr float tiny = 0x1p-150f;\nstatic_assert(false);\n')
        status, out, mixed = world.cxx(('--trace-engine=json', *args), world.scope, world.cold)
        records = [json.loads(line) for line in mixed.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        [final] = [record for record in records if 'exit_status' in record]
        assert status == final['exit_status'] == 1 and not out, records
        assert origin['kind'] == 'TuFront' and origin['warnings'] == report, origin
        assert ': error: static assertion failed' in origin['errors'] and ': warning:' not in origin['errors'], origin
        assert final['diagnostics'] == origin['warnings'] + origin['errors'], final

        status, out, stream = world.cxx(('--trace-engine=stream', *args), world.scope, world.cold)
        [origin_row] = [row for row in stream.decode().splitlines() if row.endswith('← error here')]
        assert status == 1 and not out and 'TuFront(tiny.cpp)' in origin_row and '(warnings)' in origin_row, stream
        status, styled = terminal(world, ('--trace-engine=stream', *args), YCXX_NO_DAEMON='1')
        [styled_origin] = [row for row in styled.decode().splitlines() if '← error here' in row]
        assert status == 1 and styled_origin.endswith(
            '\x1b[1;33m (warnings)\x1b[0m\x1b[1;97;41m ← error here\x1b[0m'), styled

        mixed_view = Tui(ycxx, world.scope, dict(world.cold, TERM='xterm-256color', NO_COLOR=''), size=(45, 400),
                         command=['cxx', '--trace-engine=interactive', *args])

        def selected_mixed(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            return (selected_warning(output, 'TuFront', '● executed')
                    and any('static assertion failed' in row and '\x1b[1;31m' in row for row in pane))

        try:
            assert mixed_view.read_until(lambda out: b'the build has ended' in out, timeout=15)
            mixed_view.send(b'x')
            assert mixed_view.read_until(selected_mixed, timeout=15), plain_lines(mixed_view.last_frame())
        finally:
            mixed_view.send(b'q')
            status, cooked = mixed_view.wait()
            os.close(mixed_view.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        unit.write_text('constexpr float tiny = 0x1p-149f;\nstatic_assert(tiny > 0);\n')
        assert world.cxx(('-Werror', *args), world.scope, world.cold) == (0, b'', b'')
    finally:
        world.close()


def incremental_warning_events(ycxx):
    from diagnostics import Editor, terminal

    syntax = ('-fsyntax-only',)
    object_file = ('-c', '-o', 'tiny.o')
    labels = {'executed': '● executed', 'reused': '○ reused', 'cutoff': '◐ cutoff',
              'verified': '✓ verified', 'durable': '◇ durable'}
    for kind, outcome, build_flags, fails in (('TuFront', 'reused', object_file, False),
                                              ('TuFront', 'reused', object_file, True),
                                              ('Build', 'reused', syntax, True),
                                              ('TuFront', 'cutoff', syntax, False),
                                              ('TuFront', 'cutoff', syntax, True),
                                              ('TuFront', 'verified', syntax, False),
                                              ('TuFront', 'verified', syntax, True),
                                              ('TuFront', 'durable', object_file, False),
                                              ('TuFront', 'durable', object_file, True),
                                              ('Build', 'durable', syntax, False),
                                              ('Build', 'durable', syntax, True)):
        parent_outcome = outcome if build_flags == syntax else 'executed'
        for surface in ('json', 'stream', 'interactive'):
            # Use a fresh daemon for each surface. A second object request reuses Build
            # and would no longer reach the cached frontend event.
            world = Env(ycxx)
            try:
                unit = world.scope / 'tiny.cpp'
                source = 'constexpr float tiny = 0x1p-150f;\n'
                if fails:
                    source += 'static_assert(false);\n'
                unit.write_text(source)
                flags = ('-fcompat=gcc', '-ffreestanding', unit.name)
                args = (*flags, *build_flags)
                status, out, plain = world.cxx((*flags, *syntax), world.scope, world.daemon)
                assert status == int(fails) and not out and b'rounds to zero' in plain, plain
                if outcome == 'cutoff':
                    unit.write_text(source + '\n')
                elif outcome == 'verified':
                    other = world.scope / 'other.cpp'
                    other.write_text('int unrelated = 1;\n')
                    control = ('-fcompat=gcc', '-ffreestanding', *syntax, other.name)
                    assert world.cxx(control, world.scope, world.daemon) == (0, b'', b'')
                    other.write_text('int unrelated = 2;\n')
                    assert world.cxx(control, world.scope, world.daemon) == (0, b'', b'')
                elif outcome == 'durable':
                    other = world.scope.resolve() / 'other.cpp'
                    other.write_text('int unrelated = 1;\n')
                    editor = Editor(world, world.scope)
                    try:
                        editor.open(other, 'int unrelated = 2;\n')
                        assert editor.diagnostics(other, 1, 'unrelated editor revision') == []
                    finally:
                        assert editor.finish() == 0
                if surface == 'json':
                    status, out, stream = world.cxx(('--trace-engine=json', *args), world.scope, world.daemon)
                    records = [json.loads(line) for line in stream.splitlines()]
                    [event] = [r for r in records if r.get('kind') == kind and r.get('outcome') == outcome]
                    [final] = [r for r in records if 'exit_status' in r]
                    assert status == final['exit_status'] == int(fails) and not out, records
                    assert bool(event.get('error_here')) == fails, event
                    assert 'rounds to zero' in event['warnings'], event
                    errors = event.get('errors', '')
                    assert ('static assertion failed' in errors) == fails and ': warning:' not in errors, event
                    assert event['warnings'] + errors == final['diagnostics'] == plain.decode(), final
                    if kind == 'TuFront':
                        [build] = [r for r in records if r.get('kind') == 'Build']
                        assert build['outcome'] == parent_outcome and not build.get('error_here'), build
                        assert build['warnings'] == event['warnings'] and build.get('errors', '') == errors, build
                elif surface == 'stream':
                    status, stream = terminal(world, ('--trace-engine=stream', *args))
                    rows = stream.decode().splitlines()
                    [colored] = [row for row, plain_row in zip(rows, plain_lines(rows), strict=True)
                                 if kind + '(tiny.cpp' in plain_row and outcome in plain_row]
                    assert status == int(fails) and '\x1b[1;33m (warnings)\x1b[0m' in colored, colored
                    assert ('\x1b[1;97;41m ← error here\x1b[0m' in colored) == fails, colored
                    if kind == 'TuFront':
                        [summary] = [row for row, plain_row in zip(rows, plain_lines(rows), strict=True)
                                     if 'Build(tiny.cpp' in plain_row and parent_outcome in plain_row]
                        assert '\x1b[1;33m (warnings)\x1b[0m' in summary and 'error here' not in summary, summary
                else:
                    trace = Tui(ycxx, world.scope, dict(world.daemon, TERM='xterm-256color', NO_COLOR=''), size=(45, 400),
                                command=['cxx', '--trace-engine=interactive', *args])

                    def selected(output, event_kind, event_outcome):
                        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                        rows = [row.strip() for row in plain_lines(pane)]
                        return (event_kind in rows and event_outcome in rows and 'warnings' in rows
                                and any('rounds to zero' in row and '\x1b[1;33m' in row for row in pane)
                                and any('^~~~~~~~~' in row and '\x1b[1;33m' in row for row in pane)
                                and any('help:' in row and '\x1b[1;32m' in row for row in pane)
                                and any('static assertion failed' in row and '\x1b[1;31m' in row for row in pane) == fails)

                    try:
                        assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
                        if kind == 'TuFront':
                            assert trace.read_until(lambda out: selected(out, 'Build', labels[parent_outcome]),
                                                    timeout=15), plain_lines(trace.last_frame())
                        if fails:
                            trace.send(b'x')
                        elif kind == 'TuFront':
                            rows = plain_lines([row.partition('│')[0] for row in Tui.frame_of(trace.out)])
                            build = next(i for i, row in enumerate(rows) if 'Build(tiny.cpp' in row)
                            front = next(i for i, row in enumerate(rows) if 'TuFront(tiny.cpp)' in row)
                            assert front > build
                            trace.send(b'\x1b[B' * (front - build))
                        assert trace.read_until(lambda out: selected(out, kind, labels[outcome]),
                                                timeout=15), plain_lines(trace.last_frame())
                    finally:
                        trace.send(b'q')
                        status, cooked = trace.wait()
                        os.close(trace.fd)
                    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == int(fails) and cooked, (status, cooked)
            finally:
                world.close()


def main(ycxx):
    reused_source_configuration(ycxx)
    compiler_warning_events(ycxx)
    resident_failure_summary(ycxx)
    incremental_warning_events(ycxx)
    required_daemon_failure_pane(ycxx)
    scope = Path(tempfile.mkdtemp(prefix='ycxx-tui-'))
    (scope / 'a.cpp').write_text(SOURCE)
    env = {k: v for k, v in os.environ.items() if k not in ('NO_COLOR', 'YCXX_DAEMON')}
    clip = scope / 'clip.txt'
    env.update(YCXX_NO_DAEMON='1', TERM='xterm-256color', YCXX_CLIPBOARD=f'cat > {clip}')
    # The browser opens at once, the build runs meanwhile (#939), and `q` leaves with the compile's own
    # status: whatever the same command says untraced (a host without a linker for the target fails
    # the link).
    plain = subprocess.run([ycxx, 'cxx', *COMPILE, 'a.cpp', '-o', 'a.o'], cwd=scope, env=env, capture_output=True, text=True, timeout=300)

    t = Tui(ycxx, scope, env)
    check(t.read_until(lambda o: b'ycxx trace' in o), 'the browser draws')
    check(b'\x1b[?7l' in t.out and b'\x1b[?1000h' in t.out and b'\x1b[?1002h' in t.out and b'\x1b[?1006h' in t.out, 'mouse reports on: clicks, drags, SGR')
    check(b'cell\xe2\x86\x93' in t.out, 'the tree, with its column headers')
    check(t.read_until(lambda o: b'the build has ended' in o), 'the status line says when the build has ended')
    # The tabs are in the title bar, the first row (#1119): ` ycxx trace   tree  timeline …`;
    # click the timeline's (columns 20–29, 1-based), then the tree's (14–19).
    t.read_until(lambda o: False, timeout=0.5)
    lines = plain_lines(t.last_frame())
    check(lines and lines[0].startswith(' ycxx trace   tree  timeline  histogram'), f'the title bar is drawn: {lines[:2]}')
    row = 1
    t.send(f'\x1b[<0;22;{row}M'.encode())
    t.send(f'\x1b[<0;22;{row}m'.encode())
    check(t.read_until(lambda o: b'scrub' in o), 'a click on the timeline tab shows the timeline')
    t.send(f'\x1b[<0;16;{row}M\x1b[<0;16;{row}m'.encode())
    check(t.read_until(lambda o: o.rfind(b'cell\xe2\x86\x93') > o.rfind(b'scrub')), 'a click on the tree tab shows the tree')
    # Escape and a wheel report in one read (Escape during momentum scrolling) stay two inputs: the
    # report's bytes are no keys (`6` would pick worker 6).
    t.send(b'\x1b\x1b[<65;40;10M')
    t.read_until(lambda o: False, timeout=0.7)
    check(any('w all workers' in l for l in plain_lines(t.last_frame())), 'Escape then a mouse report: no stray keys')
    # A legacy report (a terminal without 1006): a click on the timeline's tab, then its release.
    t.send(b'\x1b[M' + bytes([32, 33 + 21, 32 + row]) + b'\x1b[M' + bytes([35, 33 + 21, 32 + row]))
    check(t.read_until(lambda o: o.rfind(b'scrub') > o.rfind(b'cell\xe2\x86\x93')), 'a legacy click on the timeline tab shows the timeline')
    t.send(f'\x1b[<0;16;{row}M\x1b[<0;16;{row}m'.encode())
    check(t.read_until(lambda o: o.rfind(b'cell\xe2\x86\x93') > o.rfind(b'scrub')), 'and back to the tree')
    # A drag of the divider (│ in the column headers' row) moves it.
    t.read_until(lambda o: False, timeout=0.5)
    lines = plain_lines(t.last_frame())
    hdr = next((i for i, l in enumerate(lines) if l.startswith(' cell')), None)
    at = lines[hdr].find('│') if hdr is not None else -1
    check(at > 40, f'the divider is drawn: {lines[hdr] if hdr is not None else lines[:5]}')
    if at > 40:
        y = hdr + 1
        t.send(f'\x1b[<0;{at + 1};{y}M'.encode())
        for x in range(at, at - 21, -5):
            t.send(f'\x1b[<32;{x + 1};{y}M'.encode())
        t.send(f'\x1b[<0;{at - 19};{y}m'.encode())
        moved = lambda o: any(l.startswith(' cell') and l.find('│') == at - 20 for l in plain_lines(Tui.frame_of(o)))
        check(t.read_until(moved, timeout=10), f'a drag moves the divider from column {at} to {at - 20}: {[l for l in plain_lines(t.last_frame()) if l.startswith(" cell")]}')
    # Copying: y copies the selected cell (the first row, Build); a drag over three rows copies them.
    def osc52_last(o):
        m = re.findall(rb'\x1b\]52;c;([A-Za-z0-9+/=]*)\x07', o)
        return base64.b64decode(m[-1]).decode() if m else None
    t.send(b'g')
    t.send(b'y')
    check(t.read_until(lambda o: osc52_last(o) is not None, timeout=10), 'y writes OSC 52')
    copied = osc52_last(t.out) or ''
    check(copied.startswith('Build\n'), f'the cell: {copied[:40]!r}')
    check(t.read_until(lambda o: any('copied the cell (OSC 52, cat)' in l for l in plain_lines(Tui.frame_of(o))), timeout=5), 'the status line says how')
    check(clip.exists() and clip.read_text() == copied, 'and the same text through the clipboard command')
    lines = plain_lines(t.last_frame())
    first = next((i for i, l in enumerate(lines) if '● Build(' in l or 'Build(' in l), None)
    check(first is not None, 'the Build row is drawn')
    if first is not None:
        y = first + 1
        t.send(f'\x1b[<0;10;{y}M\x1b[<32;10;{y + 1}M\x1b[<32;10;{y + 2}M\x1b[<0;10;{y + 2}m'.encode())
        check(t.read_until(lambda o: (osc52_last(o) or '').count('\n') == 3, timeout=10), f'a drag over three rows copies three lines: {osc52_last(t.out)!r}')
        rows = osc52_last(t.out) or ''
        check(t.read_until(lambda o: any('copied 3 rows' in l for l in plain_lines(Tui.frame_of(o))), timeout=5), 'the status line says 3 rows')
        check(rows.startswith('* Build(') and clip.read_text() == rows, f'as the stream prints them: {rows[:60]!r}')
    # Keys that arrive together (key repeat a terminal was slow to draw) are drawn as one frame,
    # not one each (#1713); the selection still moves by all of them.
    t.send(b'g')
    t.read_until(lambda o: False, timeout=1)
    mark = len(t.out)
    t.send(b'j' * 30)
    t.read_until(lambda o: False, timeout=1)
    frames = len(re.findall(rb'\x1b\[\?25[lh]', t.out[mark:]))
    check(1 <= frames < 5, f'30 keys at once draw a frame or a few, not 30: {frames}')
    t.send(b'g')
    # A resize redraws at once, at the new width. The last frame is read whole first, so what
    # follows the mark can only be a redraw.
    t.read_until(lambda o: False, timeout=1)
    mark = len(t.out)
    set_size(t.fd, 30, 140)
    check(t.read_until(lambda o: b'\x1b[30;1H' in o[mark:]), 'a resize redraws')
    time.sleep(0.3)
    t.read_until(lambda o: False, timeout=0.3)
    lines = plain_lines(t.last_frame())
    check(len(lines) == 30 and all(len(l) == 140 for l in lines), f'the new frame is 30×140: {len(lines)} lines, widths {sorted(set(len(l) for l in lines))}')
    t.send(b'q')
    status, _ = t.wait()
    after = t.out[t.out.rfind(b'\x1b[?1049l') + 8:] if b'\x1b[?1049l' in t.out else t.out[-300:]
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == plain.returncode,
          f'q quits with the compile\'s status ({status}; untraced {plain.returncode}: {plain.stderr[-300:]!r}; traced printed {after[-300:]!r})')
    tail = t.out[t.out.rfind(b'\x1b[?1006l'):] if b'\x1b[?1006l' in t.out else b''
    check(b'\x1b[?1000l' in tail and b'\x1b[?7h' in tail and b'\x1b[?1049l' in tail, 'mouse reports and autowrap back as they were, and the main screen')

    # A clipboard command that never reads holds the browser 2 s at most, and is killed with what it
    # started.
    marker = scope / 'stuck.txt'
    # A subshell outlives a kill of `sh` alone: only killing the process group stops its `touch`.
    # The trace of 300 functions copies as far more than a pipe holds (64 KiB), so the write itself
    # must give up in time too.
    (scope / 'big.cpp').write_text(''.join(f'int f{i}(int x) {{ return x + {i}; }}\n' for i in range(300)) + 'int main() { return f0(0); }\n')
    t = Tui(ycxx, scope, dict(env, YCXX_CLIPBOARD=f'(sleep 6; touch {marker}) & wait'), 'big.cpp')
    check(t.read_until(lambda o: b'ycxx trace' in o), 'the browser draws (a stuck clipboard command)')
    # Live (#939): the first frame is drawn at once, while the build of 300 functions runs.
    first_frame = re.compile(rb'\x1b\[1;1H.*?\x1b\[\?25[lh]', re.S)  # the first frame whole: up to its cursor
    t.read_until(lambda o: first_frame.search(o) is not None)
    m = first_frame.search(t.out)
    first = Tui.frame_of(t.out[:m.end()] if m else t.out)
    check(any('● live' in l and 'building big.cpp' in l for l in plain_lines(first)), f'the first frame is drawn while the build runs: {plain_lines(first)[:4]}')
    check(t.read_until(lambda o: b'the build has ended' in o), 'and the build ends')
    began = time.time()
    t.send(b'Y')
    check(t.read_until(lambda o: any('copied the subtree' in l and '(OSC 52)' in l for l in plain_lines(Tui.frame_of(o))), timeout=10),
          'a command that never reads: the copy goes through OSC 52 alone')
    sent = re.findall(rb'\x1b\]52;c;([A-Za-z0-9+/=]*)\x07', t.out)
    check(sent and len(base64.b64decode(sent[-1])) > 128 * 1024, f'more than a pipe holds was copied ({len(base64.b64decode(sent[-1])) if sent else 0} bytes)')
    check(time.time() - began < 5, f'and the browser waited at most about 2 s ({time.time() - began:.1f} s)')
    t.send(b'q')
    t.wait()
    time.sleep(6)
    check(not marker.exists(), 'the command was killed, with what it started')

    signature = '__int128 transmit(__int128 value, ...)'
    (scope / 'lowered-abi.hpp').write_text(signature + ' {\n  return value;\n}\n')
    (scope / 'lowered-abi.cpp').write_text('#include "lowered-abi.hpp"\n')
    abi_command = ['cxx', '--trace-engine=interactive', '--target=x86_64-pc-linux-gnu',
                   '-ffreestanding', '-c', 'lowered-abi.cpp']
    t = Tui(ycxx, scope, env, size=(45, 360), command=abi_command)
    abi_error = 'error: x86-64 System V ABI: 128-bit integers in variadic functions are unsupported'
    abi_help = 'help: use a non-variadic signature for the 128-bit value'

    def abi_diagnostic_is_visible(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        return ('Lower' in [row.strip() for row in plain_lines(pane)]
                and any('\x1b[1;31m' in row and abi_error in row for row in pane))

    try:
        check(t.read_until(lambda out: b'the build has ended' in out and out.endswith(b'\x1b[?25l'), timeout=15),
              'the ABI error ends the build and draws its final frame')
        before_navigation = len(t.out)
        t.send(b'x')
        check(t.read_until(lambda out: len(out) > before_navigation and out.endswith(b'\x1b[?25l')
                           and abi_diagnostic_is_visible(out), timeout=15),
              'error navigation draws the complete colored ABI report')
        pane = [row.partition('│')[2] for row in t.last_frame()]
        lines = [row.strip() for row in plain_lines(pane)]
        check('Lower' in lines and sum(abi_error in row for row in lines) == 1 and 'value' not in lines,
              f'the selected Lower event presents one diagnostic: {lines}')
        check(any('lowered-abi.hpp:1:1' in row and abi_error in row for row in lines)
              and any(signature in row for row in lines)
              and any('\x1b[1;31m' in row and '^~~~~~~~~~~~' in row for row in pane)
              and any('\x1b[1;32m' in row and abi_help in row for row in pane),
              f'the ABI trace shows the header excerpt, colored underline, and repair: {lines}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the ABI failure returns the compile error and restores the terminal')

    (scope / 'bad.cpp').write_text(
        'template<class T> concept Addable = requires(T a) { a + a; };\n'
        'auto twice(Addable auto x) { return x + x; }\n'
        'struct Point {};\n'
        'int f() { return twice(Point{}); }\n')
    t = Tui(ycxx, scope, env, 'bad.cpp', size=(45, 170))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the failing build has ended')
    t.send(b'x')

    def diagnostic_is_visible(out):
        frame = Tui.frame_of(out)
        lines = plain_lines(frame)
        return (any('\x1b[1;36m' in line and 'Addable<Point>' in line for line in frame)
                and any('a + a' in line for line in lines)
                and any('^~~~' in line for line in lines))

    # A PTY can deliver the frame in several reads. Wait for the detail rows after the headline.
    check(t.read_until(diagnostic_is_visible, timeout=15),
          f'the error detail pane shows the related constraint, source, and underline: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'leaving a failed trace gives back the terminal and the compile error')

    source_line = MISSING_CLASS_SEMICOLON.rstrip('\n')
    brace = len(source_line)
    examples = (
        ('missing-semicolon.cpp', MISSING_CLASS_SEMICOLON, f'1:{brace}', source_line, ' ' * (brace - 1) + '^',
         f"help: insert ';' at missing-semicolon.cpp:1:{brace + 1}"),
        ('generated-semicolon.cpp', MISSING_MACRO_SEMICOLON, '2:1', '2 | RECORD', '^~~~~~', None),
    )
    for name, text, location, excerpt, caret, repair in examples:
        (scope / name).write_text(text)
        t = Tui(ycxx, scope, env, name, size=(40, 180))
        check(t.read_until(lambda out: b'the build has ended' in out), 'the class error ends the build')
        t.send(b'x')

        headline = f"\x1b[1;31m{name}:{location}: error: expected ';'\x1b[0m"

        def semicolon_diagnostic_is_visible(out):
            pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
            if repair is None:
                has_expected_help = all('help: insert' not in line for line in plain_lines(pane))
            else:
                has_expected_help = any(f'\x1b[1;32m{repair}\x1b[0m' in line for line in pane)
            return (any(headline in line for line in pane)
                    and any(excerpt in line for line in pane)
                    and any(f'\x1b[1;31m    | {caret}\x1b[0m' in line for line in pane)
                    and any('[dcl.pre]' in line for line in pane)
                    and has_expected_help)

        check(t.read_until(semicolon_diagnostic_is_visible, timeout=15),
              f'{name} shows the colored class diagnostic and any available repair: {plain_lines(t.last_frame())}')
        t.send(b'q')
        status, cooked = t.wait()
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              'the semicolon error returns the compile error and restores the terminal')

    (scope / 'member-gate.hpp').write_text(MEMBER_CONSTRAINT_HEADER)
    (scope / 'member-constraint.cpp').write_text('#include "member-gate.hpp"\n' + MEMBER_CONSTRAINT_CALL)
    t = Tui(ycxx, scope, env, 'member-constraint.cpp', size=(49, 260), options=('-ffreestanding',))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the member template constraint finishes the trace')
    t.send(b'x')

    def member_constraint_values_are_visible(out):
        pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
        return (any(line.strip() == 'TuFront' for line in plain_lines(pane))
                and any(re.search(r"\x1b\[1;31m[^\x1b]*no matching function for call to 'take'\x1b\[0m", line)
                        for line in pane)
                and all(any(re.search(r'\x1b\[1;36m[^\x1b]*note: this specialization supplies '
                                      + re.escape(binding) + r'\x1b\[0m', line)
                            for line in pane)
                        for binding in ('Granted = 1', 'Required = 3', 'Filter = 3')))

    check(t.read_until(member_constraint_values_are_visible, timeout=15),
          f'error navigation shows the bound values in cyan: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the rejected member call restores the terminal')

    t = Tui(ycxx, scope, env, size=(40, 180), options=('-fcheck-policy',))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the invocation rejection ends the trace')
    t.send(b'x')

    def invocation_is_visible(out):
        frame = Tui.frame_of(out)
        return (any('\x1b[1;31m' in row and "unsupported option '-fcheck-policy'" in row for row in frame)
                and any('\x1b[1;32m' in row and "use '-fcheck-policies'" in row for row in frame))

    check(t.read_until(invocation_is_visible, timeout=15),
          f'error navigation shows the invocation error and help in color: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the rejected invocation returns the error and restores the terminal')

    link_target = '--target=x86_64-pc-linux-gnu'
    subprocess.run([ycxx, 'cxx', link_target, '-c', 'a.cpp', '-o', 'link-entry.o'], cwd=scope, env=env,
                   check=True, timeout=30)
    for operands, headline in (
        (('unreadable.o',), "cannot read object file 'unreadable.o'"),
        (('link-entry.o', 'unreadable.a'), "cannot read archive 'unreadable.a'"),
    ):
        t = Tui(ycxx, scope, dict(env, LC_ALL='C'), size=(40, 180),
                command=['cxx', '--trace-engine=interactive', link_target, '-nostdlib', *operands, '-o', 'link-app'])

        def unreadable_link_input_is_visible(out):
            pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
            fragments = (('31', headline),
                         ('36', "this invocation links to 'link-app'"),
                         ('32', 'build the file before linking'))
            return (any(line.strip() == 'LinkInputs' for line in plain_lines(pane))
                    and all(any(re.search(rf'\x1b\[1;{color}m[^\x1b]*' + re.escape(fragment), line) for line in pane)
                            for color, fragment in fragments))

        try:
            check(t.read_until(lambda o: b'the build has ended' in o), 'link input validation ends the trace')
            t.send(b'x')
            check(t.read_until(unreadable_link_input_is_visible, timeout=15),
                  f'error navigation shows the link input, invocation and repair in color: {plain_lines(t.last_frame())}')
        finally:
            t.send(b'q')
            status, cooked = t.wait()
            os.close(t.fd)
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              'the rejected link input returns the error and restores the terminal')

    (scope / 'promoted.cpp').write_text("int value = 'az';\n")
    t = Tui(ycxx, scope, env, 'promoted.cpp', size=(40, 150), options=('-Werror',))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the promoted warning ends the build')
    t.send(b'x')

    def promotion_is_visible(out):
        frame = Tui.frame_of(out)
        return (any('\x1b[1;31m' in line and 'multicharacter literal' in line for line in frame)
                and any("int value = 'az';" in line for line in frame)
                and any('\x1b[1;31m' in line and '^~~~' in line for line in frame))

    check(t.read_until(promotion_is_visible, timeout=15),
          f'error-origin navigation shows the promoted warning in color: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the promoted warning returns the compile error and restores the terminal')

    floating_ranges = (
        ('float-overflow.cpp', 'float high = 0x1p128f;', "overflows 'float'", '-fcompat=spec'),
        ('double-overflow.cpp', 'double high = 1e309;', "overflows 'double'", '-fcompat=spec'),
        ('extended-overflow.cpp', 'long double high = 1e5000L;', "overflows 'long double'", '-fcompat=spec'),
        ('gcc-underflow.cpp', 'float tiny = 0x1p-150f;', 'rounds to zero', '-fcompat=gcc'),
        ('clang-underflow.cpp', 'float tiny = 0x1p-150f;', 'rounds to zero', '-fcompat=clang'),
    )
    for filename, source, cause, mode in floating_ranges:
        (scope / filename).write_text(source + '\n')
        literal = source.partition(' = ')[2].removesuffix(';')
        column = source.index(literal)
        source_row = f'1 | {source}'
        caret_row = '| ' + ' ' * column + '^' + '~' * (len(literal) - 1)
        t = Tui(ycxx, scope, env, filename, size=(42, 234), options=(mode, '-Werror'))
        try:
            check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), filename)
            t.send(b'x')

            def floating_error_visible(out):
                pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
                details = [row.strip() for row in plain_lines(pane)]
                return ('TuFront' in details and cause in ' '.join(details)
                        and any('\x1b[1;31m' in row and f'{filename}:1:{column + 1}:' in row and 'error:' in row for row in pane)
                        and any(details[i:i + 2] == [source_row, caret_row] and '\x1b[1;31m' in pane[i + 1]
                                for i in range(len(details) - 1))
                        and any('\x1b[1;32m' in row and 'help:' in row for row in pane))

            check(t.read_until(floating_error_visible, timeout=15),
                  f'{filename} shows the promoted floating-point warning: {plain_lines(t.last_frame())}')
        finally:
            t.send(b'q')
            status, cooked = t.wait()
            os.close(t.fd)
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, filename)

        t = Tui(ycxx, scope, env, filename, size=(42, 234), options=(mode,))
        try:
            check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), filename)
        finally:
            t.send(b'q')
            status, cooked = t.wait()
            os.close(t.fd)
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked, filename)
        _, restored, report = t.out.rpartition(b'\x1b[?1049l')
        check(restored and b'\x1b[1;33mwarning\x1b[0m' in report and cause.encode() in report
              and source.encode() in report and b'\x1b[1;33m^' in report and b'\x1b[1;32mhelp\x1b[0m' in report,
              (filename, 'ordinary floating warning after restoring the terminal', report))

    (scope / 'arity.hpp').write_text('#define ONE(x) x\n')
    (scope / 'arity.cpp').write_text('#include "arity.hpp"\nint value = ONE(1, 345);\n')
    t = Tui(ycxx, scope, env, 'arity.cpp', size=(44, 230))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the preprocessing failure ends the build')
    t.send(b'x')

    def preprocessing_error_is_visible(out):
        frame = Tui.frame_of(out)
        return (any(line.partition('│')[2].strip() == 'Pp' for line in plain_lines(frame))
                and any('\x1b[1;31m' in line.partition('│')[2] and '^~~' in line for line in frame)
                and any('\x1b[1;36m' in line and 'arity.hpp:1:9:' in line and 'macro defined here' in line
                        for line in frame)
                and any('#define ONE(x) x' in line for line in frame))

    check(t.read_until(preprocessing_error_is_visible, timeout=15),
          f'the Pp error origin shows the extra argument and definition in color: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the preprocessing error returns its status and restores the terminal')

    (scope / 'literal.cpp').write_text('#if 0\n"skipped\n#endif\nint value;\n')
    t = Tui(ycxx, scope, env, 'literal.cpp', size=(42, 225))
    try:
        check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), 'the lexical failure ends the build')
        t.send(b'x')

        def lexical_error_is_visible(out):
            pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
            return (any(line.strip() == 'Pp' for line in plain_lines(pane))
                    and any('\x1b[1;31m' in line and 'literal.cpp:2:1: error: missing terminating' in line for line in pane)
                    and any('2 | "skipped' in line for line in pane)
                    and any('\x1b[1;31m' in line and '^~~~~~~~' in line for line in pane))

        check(t.read_until(lexical_error_is_visible, timeout=15),
              f'the Pp error origin shows the unterminated string in color: {plain_lines(t.last_frame())}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the lexical error returns its status and restores the terminal')

    (scope / 'budget-zero.cpp').write_text('#include <ycxx/effects/runtime.hpp>\n'
                                           'struct Send {};\nycxx::effects::budget<Send, 0> quota;\n')
    t = Tui(ycxx, scope, env, 'budget-zero.cpp', size=(46, 340),
            options=('-I', str(POLICIES_INCLUDE)))

    def rejected_budget_visible(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        rows = [row.strip() for row in plain_lines(pane)]
        headline = "budget-zero.cpp:3:16: error: the constraints of 'budget' are not satisfied"
        note = 'runtime.hpp:8:59: note: this constraint evaluated to false'
        budget_marker = '| ' + ' ' * 15 + '^~~~~~~~~~~~~~~'
        constraint_marker = '| ' + ' ' * 58 + '^~~~~~~~~~~'
        return ('TuFront' in rows
                and any(headline in row and '\x1b[1;31m' in row for row in pane)
                and any('3 | ycxx::effects::budget<Send, 0> quota;' == rows[i]
                        and '\x1b[1;31m' in pane[i + 1] and budget_marker == rows[i + 1]
                        for i in range(len(rows) - 1))
                and note in ' '.join(rows)
                and any('runtime.hpp:8:59: note:' in row and '\x1b[1;36m' in row for row in pane)
                and any('8 | template<class Tag, unsigned long long Maximum> requires (Maximum > 0)' == rows[i]
                        and '\x1b[1;36m' in pane[i + 1] and constraint_marker == rows[i + 1]
                        for i in range(len(rows) - 1))
                and any('this specialization supplies Maximum = 0' in row and '\x1b[1;36m' in row for row in pane))

    try:
        check(t.read_until(lambda out: b'the build has ended' in out and out.endswith(b'\x1b[?25l'), timeout=15),
              'the rejected budget ends the build')
        before_navigation = len(t.out)
        t.send(b'x')
        check(t.read_until(lambda out: len(out) > before_navigation and out.endswith(b'\x1b[?25l')
                           and rejected_budget_visible(out), timeout=15),
              f'the rejected budget shows its specialization, constraint, and binding in color: {plain_lines(t.last_frame())}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the rejected budget returns the compile error and restores the terminal')

    (scope / 'template-parameters.hpp').write_text(EXPLICIT_TEMPLATE_DECLARATION)
    (scope / 'explicit-template-argument.cpp').write_text('#include "template-parameters.hpp"\n' + EXPLICIT_TEMPLATE_USE)
    t = Tui(ycxx, scope, env, 'explicit-template-argument.cpp', size=(44, 320))

    def explicit_argument_visible(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        rows = [row.strip() for row in plain_lines(pane)]
        caret = '| ' + ' ' * EXPLICIT_TEMPLATE_USE.index('char') + '^~~~'
        return ('TuFront' in rows
                and any("argument 2 to template 'cells' must be a constant value" in row and '\x1b[1;31m' in row
                        for row in pane)
                and any(row == f'2 | {EXPLICIT_TEMPLATE_USE.rstrip()}' and rows[i + 1] == caret
                        and '\x1b[1;31m' in pane[i + 1] for i, row in enumerate(rows[:-1]))
                and any('template-parameters.hpp:2:' in row and '\x1b[1;36m' in row for row in pane)
                and any("names parameter 2 'Count'" in row and '\x1b[1;36m' in row for row in pane)
                and any("help: supply a constant template argument for parameter type 'int'" in row
                        and '\x1b[1;32m' in row for row in pane))

    try:
        check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), 'the wrong template argument ends the build')
        t.send(b'x')
        check(t.read_until(explicit_argument_visible, timeout=15),
              f'the template argument and declaration appear in color: {plain_lines(t.last_frame())}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the wrong template argument returns the compile error and restores the terminal')

    arithmetic_cases = (
        (POLICY_BUDGET, 'up to 2 times', 'budget.cpp:8:10',
         ('8 |   return send(n);', 'budget.cpp:7:3: note: this call may use the effect up to 1 time'),
         'reduce the effect uses', '^~~~~~~'),
        (POLICY_BUDGET_LOOP, 'cannot establish a finite usage bound', 'budget.cpp:7:19',
         ('7 |   while (n-- > 0) send(n);',), 'including calls in loops', '^~~~~~~'),
    )
    for source, headline, location, evidence, help_text, underline in (*arithmetic_cases, *budget_control_reports()):
        (scope / 'budget.cpp').write_text(source)
        t = Tui(ycxx, scope, env, 'budget.cpp', size=(45, 240),
                options=('-fcheck-policies', '-I', str(POLICIES_INCLUDE)))
        check(t.read_until(lambda o: b'the build has ended' in o), 'the policy failure ends the build')
        t.send(b'x')

        def budget_is_visible(out):
            panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
            details = ' '.join(line.strip() for line in plain_lines(panes))
            column = int(location.rsplit(':', 1)[1])
            marker = f'| {" " * (column - 1)}{underline}'
            return ('allows at most 1 use' in details and headline in details
                    and all(label in details for label in evidence)
                    and any('\x1b[1;31m' in line and location in line for line in panes)
                    and any('\x1b[1;31m' in line and SGR.sub('', line).strip() == marker for line in panes)
                    and any('\x1b[1;36m' in line and 'limit comes from this effect contract' in line for line in panes)
                    and any('\x1b[1;32m' in line and help_text in line for line in panes))

        check(t.read_until(budget_is_visible, timeout=15),
              f'policy budget shows the error, contract and help in color: {plain_lines(t.last_frame())}')
        t.send(b'q')
        status, cooked = t.wait()
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              'the policy failure returns the compile error and restores the terminal')

    (scope / 'effect-service.hpp').write_text(POLICY_EFFECT_CALL_DECLARATIONS)
    (scope / 'effect-calls.cpp').write_text(POLICY_EFFECT_CALLS)
    t = Tui(ycxx, scope, env, 'effect-calls.cpp', size=(48, 350),
            options=('-ffreestanding', '-fcheck-policies', '-I', str(POLICIES_INCLUDE)))

    def effect_contracts_are_visible(out):
        pane = [line.partition('│')[2] for line in Tui.frame_of(out)]
        lines = [line.strip() for line in plain_lines(pane)]
        checks = (
            ('31', "'publish' may use effect 'Send', which the caller's contract does not allow"),
            ('31', "cannot verify the effects of 'external' because it has no effect contract"),
            ('36', 'effect-calls.cpp:3:3: note: this contract lists the effects the caller permits'),
            ('36', "effect-service.hpp:5:3: note: the called function's contract permits 'Send'"),
            ('36', "effect-calls.cpp:6:3: note: this contract requires each call's effects to be known"),
            ('32', "help: use a call within the declared effects, or allow the effect named by the callee's contract"),
            ('32', "help: declare the called function's effects"),
        )
        spans = (('4 |   return publish(42);', '|          ^~~~~~~~~~~'),
                 ('7 |   return external(42);', '|          ^~~~~~~~~~~~'))
        return ('Build' in lines and lines.count('see: ' + POLICY_EFFECT_CALL_GUIDE) == 2
                and all(any(lines[i] == excerpt and lines[i + 1] == marker and '\x1b[1;31m' in pane[i + 1]
                            for i in range(len(lines) - 1)) for excerpt, marker in spans)
                and all(any(f'\x1b[1;{color}m' in row and text in SGR.sub('', row) for row in pane)
                        for color, text in checks))

    try:
        check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), 'the effect failures end the build')
        t.send(b'x')
        check(t.read_until(effect_contracts_are_visible, timeout=15),
              f'the selected effect report shows both calls and their contracts in color: {plain_lines(t.last_frame())}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the effect contract failures return the compile error and restore the terminal')

    (scope / 'uncapped.hpp').write_text(POLICY_BUDGET_UNCAPPED_DECLARATION)
    (scope / 'missing-limit.cpp').write_text(POLICY_BUDGET_UNCAPPED_CALL)
    t = Tui(ycxx, scope, env, 'missing-limit.cpp', size=(46, 260),
            options=('-fcheck-policies', '-I', str(POLICIES_INCLUDE)))
    try:
        check(t.read_until(lambda out: b'the build has ended' in out, timeout=15), 'the missing callee limit ends the build')
        t.send(b'x')

        def missing_limit_is_visible(out):
            panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
            lines = [line.strip() for line in plain_lines(panes)]
            details = ' '.join(lines)
            def annotated_excerpt(excerpt, marker, color, note=None):
                return any(lines[i] == excerpt and lines[i + 1] == marker and color in panes[i + 1]
                           and (note is None or (lines[i - 1] == note and color in panes[i - 1]))
                           for i in range(1, len(lines) - 1))

            return ("'send' declares no limit" in details
                    and any('\x1b[1;31m' in line and 'missing-limit.cpp:3:10' in line for line in panes)
                    and annotated_excerpt('3 |   return send(n);', '|          ^~~~~~~', '\x1b[1;31m')
                    and annotated_excerpt('2 | [[=fx::contract<One>{}]] int run(int n) noexcept {', '|   ^', '\x1b[1;36m',
                                          'missing-limit.cpp:2:3: note: the limit comes from this effect contract')
                    and annotated_excerpt('6 | [[=fx::trusted_contract<Unbounded>{}]] int send(int) noexcept;',
                                          '|   ^', '\x1b[1;36m',
                                          "uncapped.hpp:6:3: note: the called function's contract lists this effect without a per-call limit")
                    and any('\x1b[1;32m' in line and 'help: declare a finite limit on the called function' in line
                            for line in panes))

        check(t.read_until(missing_limit_is_visible, timeout=15),
              f'caller and callee contracts are shown in the budget trace: {plain_lines(t.last_frame())}')
    finally:
        t.send(b'q')
        status, cooked = t.wait()
        os.close(t.fd)
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the missing limit returns the policy error and restores the terminal')

    for text, construct, statement in OWNERSHIP_CONTROL_CASES:
        (scope / 'ownership-control.cpp').write_text(ownership_control_source(statement))
        t = Tui(ycxx, scope, env, 'ownership-control.cpp', size=(44, 240), options=OWNERSHIP_CONTROL_FLAGS)
        check(t.read_until(lambda o: b'the build has ended' in o), f'ownership verification stops at {construct}')
        t.send(b'x')

        def control_error_is_visible(out):
            panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
            details = ' '.join(line.strip() for line in plain_lines(panes))
            marker = '^' + '~' * (len(text) - 1)
            return (f'ownership checking cannot verify resource lifetimes across {construct}' in details
                    and any('\x1b[1;31m' in line and marker in line for line in panes)
                    and any('\x1b[1;36m' in line and "affine resource 'p'" in line for line in panes)
                    and any('\x1b[1;32m' in line and 'help' in line for line in panes))

        check(t.read_until(control_error_is_visible, timeout=15),
              f'ownership trace shows the control flow and live owner in color: {plain_lines(t.last_frame())}')
        t.send(b'q')
        status, cooked = t.wait()
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              'the ownership failure returns the compile error and restores the terminal')

    for case in OWNERSHIP_EXIT_CASES:
        unit = scope / 'linear-ownership.cpp'
        unit.write_text(case.source)
        # The detail pane starts at 60% of the screen. Keep report lines intact for range assertions.
        t = Tui(ycxx, scope, env, unit.name, size=(46, 384), options=OWNERSHIP_CONTROL_FLAGS)
        try:
            check(t.read_until(lambda out: b'the build has ended' in out, timeout=15),
                  f'{case.name} finishes checking ownership')
            t.send(b'x')

            def ownership_exit_is_visible(out):
                panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
                lines = [line.strip() for line in plain_lines(panes)]
                start = case.source_range['start']
                line, column = start['line'] + 1, start['character']
                marker = '^' + '~' * (len(case.span) - 1)
                owner_marker = '^' + '~' * (len(case.owner_span) - 1)
                owner_column = case.owner_line.index(case.owner_span)
                return ('Build' in lines and '● executed' in lines
                        and any('\x1b[1;31m' in pane and case.headline in pane for pane in panes)
                        and any(lines[i] == f'{line} | {case.line}'
                                and lines[i + 1] == f'| {" " * column}{marker}'
                                and '\x1b[1;31m' in panes[i + 1] for i in range(len(lines) - 1))
                        and any('\x1b[1;36m' in pane and case.owner_note in pane for pane in panes)
                        and any(lines[i].endswith(f'| {case.owner_line}')
                                and lines[i + 1] == f'| {" " * owner_column}{owner_marker}'
                                and '\x1b[1;36m' in panes[i + 1] for i in range(len(lines) - 1))
                        and any('\x1b[1;32m' in pane and case.help in pane for pane in panes))

            check(t.read_until(ownership_exit_is_visible, timeout=15),
                  f'{case.name} shows the operation, live owner, and repair in color: {plain_lines(t.last_frame())}')
        finally:
            t.send(b'q')
            status, cooked = t.wait()
            os.close(t.fd)
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              f'{case.name} returns the policy error and restores the terminal')

    _, variant_cases = ownership_variant_cases()
    for case in variant_cases:
        unit = scope / 'owner-variant.cpp'
        unit.write_text(case.source)
        t = Tui(ycxx, scope, env, unit.name, size=(42, 340), options=OWNERSHIP_CONTROL_FLAGS)
        try:
            check(t.read_until(lambda out: b'the build has ended' in out, timeout=15),
                  f'{case.name} finishes checking the variant selection')
            t.send(b'x')

            def variant_selection_is_visible(out):
                panes = [line.partition('│')[2] for line in Tui.frame_of(out)]
                lines = [line.strip() for line in plain_lines(panes)]
                start = case.source_range['start']
                line, column = start['line'] + 1, start['character']
                marker = '^' + '~' * (len(case.expression) - 1)
                if case.evidence and not any('\x1b[1;36m' in pane and f'note: {case.evidence}' in pane for pane in panes):
                    return False
                if case.related_start:
                    previous_line, previous_column = case.related_start
                    note_heading = f'{unit.name}:{previous_line + 1}:{previous_column + 1}: note: {case.related}'
                    prior_notes = [i for i, row in enumerate(lines) if case.related in row and '\x1b[1;36m' in panes[i]]
                    if len(prior_notes) != 1:
                        return False
                    [previous] = prior_notes
                    previous_marker = f'| {" " * previous_column}^'
                    if (lines[previous:previous + 2] != [note_heading, f'{previous_line + 1} | {case.related_line}']
                            or previous + 2 >= len(lines) or '\x1b[1;36m' not in panes[previous + 2]):
                        return False
                    if case.evidence:
                        if not lines[previous + 2].startswith(previous_marker):
                            return False
                    elif lines[previous + 2] != previous_marker + '~' * (len(case.expression) - 1):
                        return False
                return ('Build' in lines and '● executed' in lines
                        and any('\x1b[1;31m' in pane and case.headline in pane for pane in panes)
                        and any(lines[i] == f'{line} | {case.line}'
                                and lines[i + 1] == f'| {" " * column}{marker}'
                                and '\x1b[1;31m' in panes[i + 1] for i in range(len(lines) - 1))
                        and any('\x1b[1;32m' in pane and case.help in pane for pane in panes))

            check(t.read_until(variant_selection_is_visible, timeout=15),
                  f'{case.name} shows the selector, evidence, and repair in color: {plain_lines(t.last_frame())}')
        finally:
            t.send(b'q')
            status, cooked = t.wait()
            os.close(t.fd)
        check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
              f'{case.name} returns the variant error and restores the terminal')

    t = Tui(ycxx, scope, dict(env, YCXX_THREADS='many'), options=('-Werror',))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the build ends with a worker setting warning')
    check(b'ignoring YCXX_THREADS' not in t.out, 'the worker warning stays out of the live browser display')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and cooked,
          'a worker warning preserves success with -Werror and restores the terminal')
    check(b'\x1b[1;33mwarning\x1b[0m: ignoring YCXX_THREADS="many"' in t.out
          and b'\x1b[1;32mhelp\x1b[0m: set YCXX_THREADS' in t.out,
          'the worker warning and help use the shared ANSI diagnostic after the browser closes')

    (scope / 'blocked.d').mkdir()
    prior_object = (scope / 'a.o').read_bytes()
    t = Tui(ycxx, scope, env, size=(42, 220), options=('-MD', '-MF', 'blocked.d'))
    check(t.read_until(lambda o: b'the build has ended' in o), 'the output failure ends the build')
    t.send(b'x')

    def publication_is_visible(out):
        frame = Tui.frame_of(out)
        return (any('\x1b[1;31m' in line and "cannot write dependency file 'blocked.d': it is a directory" in line
                    for line in frame)
                and any('\x1b[1;32m' in line and "pass a file path to '-MF'" in line for line in frame))

    check(t.read_until(publication_is_visible, timeout=15),
          f'error-origin navigation shows the publication failure in color: {plain_lines(t.last_frame())}')
    t.send(b'q')
    status, cooked = t.wait()
    check(os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked,
          'the publication failure returns a nonzero status and restores the terminal')
    check((scope / 'a.o').read_bytes() == prior_object, 'the blocked dependency file preserves the previous object')

    world = Env(ycxx)
    try:
        (world.scope / 'a.cpp').write_text(SOURCE)
        (world.scope / 'blocked.d').mkdir()
        watch_env = dict(world.daemon, TERM='xterm-256color', NO_COLOR='', YCXX_THREADS='2')
        t = Tui(ycxx, world.scope, watch_env, size=(42, 360), options=('--watch', '-MD', '-MF', 'blocked.d'))
        check(t.read_until(lambda o: b'OutputPublication' in o), 'the watch trace shows a failed output node')

        def compiler_watch_shows_summary(out):
            tree = [row.partition('│')[0] for row in Tui.frame_of(out)]
            return any('request(build 1)' in plain and "cannot write dependency file 'blocked.d': it is a directory" in plain
                       and '(error below: ' in plain and '\x1b[1;31m' in row
                       for plain, row in zip(plain_lines(tree), tree))

        check(t.read_until(compiler_watch_shows_summary, timeout=15),
              f'the compiler watch request names the output failure: {plain_lines(t.last_frame())}')
        t.send(b'x')
        check(t.read_until(publication_is_visible, timeout=15),
              f'watch error-origin navigation shows the publication failure in color: {plain_lines(t.last_frame())}')
        t.send(b'q')
        _, cooked = t.wait()
        check(cooked, 'closing watch restores the terminal')
        world.pid()
    finally:
        world.close()

    for sig in (signal.SIGTERM, signal.SIGABRT):
        t = Tui(ycxx, scope, env)
        check(t.read_until(lambda o: b'ycxx trace' in o), f'the browser draws ({sig.name})')
        mark = len(t.out)
        os.kill(t.pid, sig)
        status, cooked = t.wait()
        check(os.WIFSIGNALED(status) and os.WTERMSIG(status) == sig, f'{sig.name} still ends the process by that signal (status {status})')
        after = t.out[mark:]
        check(b'\x1b[?1006l' in after and b'\x1b[?1000l' in after and b'\x1b[?1049l' in after, f'{sig.name} gives the terminal back: {after[-80:]!r}')
        check(cooked, f'{sig.name} restores cooked mode')

    if failures:
        print(f'daemon.trace_tui: {len(failures)} check(s) failed', file=sys.stderr)
        return 1
    print('daemon.trace_tui: all checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main(os.path.abspath(sys.argv[1])))
