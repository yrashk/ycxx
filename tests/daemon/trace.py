#!/usr/bin/env python3
"""The engine trace through the daemon (#245).

    tests/daemon/trace.py <ycxx>

- `ycxx cxx --trace-engine` through a private daemon: a cold build executes cells, a second
  build of the same files executes none and shows its root reused, a whitespace edit shows early
  cutoff; the output equals an untraced in-process build's, and a non-terminal gets no colors.
- `ycxx ctl trace` attached to the daemon sees each request under its own header, and exits when
  the daemon shuts down.
- A watcher that stops reading never slows builds, and does not keep the daemon from stopping
  (LESSONS: a long-lived connection's lifetime).
- `--trace-engine=json`: every stderr line is a JSON object (events with their values, the
  diagnostics and exit status, the summary), for tools and agents.
- Trace details show the compiler's file, line and column for source errors (#404).
- Source spans (#638): events through the daemon carry the cell's file and lines.
- Memory (#274): events carry their bytes in the schema docs/TRACE.md gives, the summary its
  totals and kinds, the stream a memory line, and `ctl status` the daemon's memory.
- `ycxx cxx --watch --trace-engine` builds again when a header the build read changes, and only
  then: an unrelated file changes nothing.
"""
import json, os, re, subprocess, sys, tempfile, threading, time, shutil
from pathlib import Path

from process import Env
from runtime_dir import runtime_root

failures = []


def fail(what):
    failures.append(what)
    print(f'FAILED: {what}', file=sys.stderr)


def check(ok, what):
    if not ok:
        fail(what)


SOURCE = 'int square(int x) { return x * x; }\nint main() { return square(3) - 9; }\n'
EDITED = 'int square(int x) {\n  return x  *  x;\n}\nint main() { return square(3) - 9; }\n'


def worker_settings(ycxx):
    world = Env(ycxx)
    try:
        (world.scope / 'a.cpp').write_text(SOURCE)
        args = ['--trace-engine=json', '-ffreestanding', '-fsyntax-only', '-Werror', 'a.cpp']
        invalid = {'YCXX_THREADS': 'many\nworkers', 'YCXX_CHAOS_SEED': '18446744073709551616'}
        count = r'ycxx: warning: ignoring YCXX_THREADS="many\nworkers": expected an unsigned decimal integer'
        seed = ('ycxx: warning: ignoring YCXX_CHAOS_SEED="18446744073709551616": '
                'the value does not fit in an unsigned 64-bit integer')

        def result(command, env):
            status, stdout, stderr = world.cxx(command, world.scope, dict(env, **invalid))
            records = [json.loads(line) for line in stderr.splitlines()]
            assert status == 0 and not stdout, (status, stdout, stderr)
            assert all('errors' not in event for event in records), records
            end, = [record for record in records if 'exit_status' in record]
            assert end['exit_status'] == 0, end
            return end['diagnostics'].splitlines()

        full = result(args, world.cold)
        assert full[::3] == [count, seed], full
        assert 'available CPUs' in full[1] and 'from 1 to 256' in full[2], full
        assert 'usual worker scheduling' in full[4] and 'decimal seed' in full[5], full
        assert result([*args, '-fdiagnostics-plain-output'], world.cold) == [count, seed]
        status, stdout, stderr = world.cxx(['-fdiagnostics-plain-output', '--unknown-worker-test', 'a.cpp'],
                                          world.scope, dict(world.cold, **invalid))
        assert status == 1 and not stdout and stderr.decode().splitlines()[:2] == [count, seed], stderr
        assert b'help:' not in stderr and b'\x1b' not in stderr, stderr

        assert result(args, world.daemon) == []
        assert result(args, world.daemon) == []
        log, = Path(world.runtime).glob('*.log')
        log_lines = log.read_text().splitlines()
        assert log_lines.count(count) == 1 and log_lines.count(seed) == 1, log_lines
        assert any(line.startswith('help: set YCXX_THREADS') for line in log_lines), log_lines
    finally:
        world.close()


def json_trace_with_non_utf8_path(ycxx):
    # PARITY: by design: Linux filesystems can preserve raw non-UTF-8 filename bytes.
    if sys.platform != 'linux':
        return
    world = Env(ycxx)
    try:
        filename = os.fsdecode(b'source-\xff.cpp')
        escaped = r'source-\xff.cpp'
        (world.scope / filename).write_text('int read() { return missing; }\n')
        flags = ['--trace-engine=json', '--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', filename]
        for execution in (world.cold, world.daemon):
            status, stdout, stderr = world.cxx(flags, world.scope, execution)
            assert status == 1 and not stdout, (status, stdout, stderr)
            records = [json.loads(line) for line in stderr.decode('utf-8').splitlines()]
            files = [record['key'] for record in records if record.get('kind') == 'FileContent']
            assert any(key.endswith(escaped) for key in files), files
            [summary] = [record for record in records if 'exit_status' in record]
            assert escaped in summary['diagnostics'] and "undeclared" in summary['diagnostics'], summary
    finally:
        world.close()


def backend_cleanup_report(ycxx):
    from diagnostics import terminal
    from trace_tui import Tui, plain_lines

    world = Env(ycxx)
    try:
        scope = world.scope
        fixture = Path(__file__).resolve().parents[1] / 'unit/pipeline/linux_local_unwind/throwing_destructor.cpp'
        unit = scope / fixture.name
        original = fixture.read_text()
        target = '--target=x86_64-pc-linux-gnu'
        flags = [target, '-c', unit.name, '-o', 'rejected.o']
        headline = 'this operation may throw while a local object still needs cleanup that YCXX cannot generate'
        note = 'this local object must be destroyed if the operation throws'
        help_text = 'if the called function cannot throw, declare that guarantee with noexcept at its declaration and definition'
        call = '    may_throw();'
        caret = '^' + '~' * (len('may_throw()') - 1)
        marker = '|     ' + caret

        def check_json(options, expected):
            forwarded = ('Build', 'Tu', 'Lower', 'FunctionIr', 'FunctionGen')
            for mode, kinds in ((world.cold, forwarded), (world.daemon, forwarded), (world.daemon, ('Build',))):
                status, _, encoded = world.cxx(['--trace-engine=json', *options], scope, mode)
                records = [json.loads(row) for row in encoded.splitlines()]
                [origin] = [event for event in records if event.get('error_here')]
                [result] = [event for event in records if 'exit_status' in event]
                expected_origin = ('Build', 'reused') if len(kinds) == 1 else ('FunctionGen', 'executed')
                assert status == result['exit_status'] == 1 and result['diagnostics'] == expected, result
                assert (origin['kind'], origin['outcome']) == expected_origin, origin
                for kind in kinds:
                    errors = [event['errors'] for event in records if event.get('kind') == kind and event.get('errors')]
                    assert errors and all(error == expected for error in errors), (kind, records)

        def check_stream(options, expected):
            for execution, kind, outcome in ((world.cold, 'FunctionGen', 'executed'), (world.daemon, 'Build', 'reused')):
                status, stdout, stderr = world.cxx(['--trace-engine=stream', *options], scope, execution)
                assert status == 1 and not stdout and b'\x1b' not in stderr, stderr
                lines = stderr.decode().splitlines()
                [index] = [i for i, row in enumerate(lines)
                           if f'{kind}(' in row and outcome in row and '← error here' in row]
                expected_lines = expected.splitlines()
                details = lines[index + 1:index + 1 + len(expected_lines)]
                indentation = details[0][:len(details[0]) - len(details[0].lstrip())]
                assert [row.removeprefix(indentation) for row in details] == expected_lines, lines

        def check_terminal_and_trace(options, report, expected_marker, expected_help):
            status, styled = terminal(world, options)
            assert status == 1 and all(sequence in styled for sequence in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), styled
            assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

            trace = Tui(ycxx, scope, dict(world.cold, TERM='xterm-256color', NO_COLOR=''), size=(44, 440),
                        command=['cxx', '--trace-engine=interactive', *options])

            def selected_cleanup(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                lines = plain_lines(pane)
                return ('FunctionGen' in [row.strip() for row in lines]
                        and any(headline in row and '\x1b[1;31m' in row for row in pane)
                        and any(line.rstrip().endswith(expected_marker) and '\x1b[1;31m' in row
                                for line, row in zip(lines, pane, strict=True))
                        and any(note in row and '\x1b[1;36m' in row for row in pane)
                        and any('Guard guard{count};' in row for row in lines)
                        and any(expected_help in row and '\x1b[1;32m' in row for row in pane))

            try:
                assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
                trace.send(b'x')
                assert trace.read_until(selected_cleanup, timeout=15), plain_lines(trace.last_frame())
            finally:
                trace.send(b'q')
                status, cooked = trace.wait()
                os.close(trace.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        for prefix in ('', '\n'):
            unit.write_text(prefix + original)
            assert world.cxx([target, '-fsyntax-only', unit.name], scope, world.cold) == (0, b'', b'')
            status, out, report = world.cxx(flags, scope, world.cold)
            text = report.decode()
            shift = len(prefix)
            assert status == 1 and not out and not (scope / 'rejected.o').exists(), text
            assert f'{unit.name}:{10 + shift}:5: error: {headline}' in text, text
            assert f'{10 + shift} | {call}' in text and marker in text, text
            assert re.search(rf'{unit.name}:{9 + shift}:\d+: note: {note}', text), text
            assert 'Guard guard{count};' in text and help_text in text and '[except.ctor]' in text, text
            check_json(flags, text)

        check_terminal_and_trace(flags, report, caret, help_text)
        check_stream(flags, report.decode())

        unit.write_text(original.replace('void may_throw();', 'void may_throw() noexcept;'))
        assert world.cxx(flags, scope, world.daemon) == (0, b'', b'')
        assert (scope / 'rejected.o').is_file()

        # An allocation can throw before the new object exists. Its pending destructor
        # belongs to the guard already in scope.
        allocation = scope / 'throwing-allocation.cpp'
        for allocated in ('new int', 'new int[size]'):
            prefix = original[:original.index('extern "C" void checked')] + 'int* allocate(int size, int* count) {\n'
            allocation.write_text(prefix + f'    Guard guard{{count}};\n    return {allocated};\n}}\n')
            assert world.cxx([target, '-fsyntax-only', allocation.name], scope, world.cold) == (0, b'', b'')
            allocated_output = scope / 'allocation.o'
            allocation_flags = [target, '-c', allocation.name, '-o', allocated_output.name]
            status, _, report = world.cxx(allocation_flags, scope, world.cold)
            allocation_marker = '| ' + ' ' * 11 + '^' + '~' * (len(allocated) - 1)
            allocation_help = 'perform the allocation before constructing the local object'
            assert status == 1 and headline.encode() in report and note.encode() in report, report
            assert f'return {allocated};'.encode() in report and allocation_marker.encode() in report, report
            assert allocation_help.encode() in report and b'noexcept' not in report, report
            assert not allocated_output.exists()
            check_json(allocation_flags, report.decode())
            check_terminal_and_trace(allocation_flags, report, '^' + '~' * (len(allocated) - 1), allocation_help)
            allocation.write_text(prefix + f'    int* storage = {allocated};\n    Guard guard{{count}};\n    return storage;\n}}\n')
            assert world.cxx(allocation_flags, scope, world.daemon) == (0, b'', b'')
            allocated_output.unlink()

        callback = scope / 'throwing-callback.cpp'
        declaration = 'void (*callback)()'
        callback_text = original.replace('checked(int* count)', f'checked(int* count, {declaration})')
        callback_text = callback_text.replace('    may_throw();', '    callback();')
        callback.write_text(callback_text)
        callback_flags = [target, '-c', callback.name, '-o', 'callback.o']
        status, _, report = world.cxx(callback_flags, scope, world.cold)
        callback_help = 'use a function pointer or reference type that carries the noexcept guarantee'
        assert status == 1 and headline.encode() in report and note.encode() in report, report
        assert b'callback();' in report and b'|     ^~~~~~~~~~' in report, report
        assert callback_help.encode() in report and help_text.encode() not in report, report
        check_json(callback_flags, report.decode())
        check_terminal_and_trace(callback_flags, report, '^~~~~~~~~~', callback_help)
        callback.write_text(callback_text.replace(declaration, declaration + ' noexcept'))
        assert world.cxx(callback_flags, scope, world.daemon) == (0, b'', b'')
    finally:
        world.close()


def main(ycxx):
    worker_settings(ycxx)
    json_trace_with_non_utf8_path(ycxx)
    backend_cleanup_report(ycxx)
    runtime = tempfile.mkdtemp(prefix='yt', dir=runtime_root('yt'))
    os.chmod(runtime, 0o700)
    scope = Path(tempfile.mkdtemp(prefix='ycxx-trace-'))
    (scope / '.ycxx').write_text('')
    base = {k: v for k, v in os.environ.items() if k not in ('YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_ROOT', 'NO_COLOR')}
    base.update(YCXX_RUNTIME_DIR=runtime, YCXX_DAEMON_IDLE_EXIT='300', YCXX_THREADS='4')
    daemon = dict(base, YCXX_DAEMON='require')
    target = '--target=arm64-apple-darwin'
    watchers = []
    try:
        src = scope / 'a.cpp'
        src.write_text(SOURCE)

        def cxx(*args, env=daemon):
            return subprocess.run([ycxx, 'cxx', target, *args], cwd=scope, env=env,
                                  capture_output=True, text=True, timeout=300)

        invalid = dict(base, YCXX_DAEMON='maybe', YCXX_TRACE_ENGINE='pretty')
        settings = cxx('--no-daemon', '--trace-engine=json', '-fsyntax-only', 'a.cpp', env=invalid)
        records = [json.loads(line) for line in settings.stderr.splitlines()]
        warnings = [record['warning'] for record in records if 'warning' in record]
        assert settings.returncode == 0 and len(warnings) == 1, settings
        assert 'ignoring YCXX_DAEMON="maybe"' in warnings[0] and 'runs without the daemon' in warnings[0], warnings
        assert 'YCXX_TRACE_ENGINE' not in settings.stderr, settings
        fallback = cxx('--no-daemon', '-fsyntax-only', 'a.cpp', env=dict(base, YCXX_TRACE_ENGINE='pretty'))
        assert fallback.returncode == 0 and 'ignoring YCXX_TRACE_ENGINE="pretty"' in fallback.stderr, fallback
        assert 'note: using stream mode' in fallback.stderr and 'trace: ' in fallback.stderr, fallback

        blocked = cxx('--watch', '--no-daemon', '--trace-engine=json', '-fsyntax-only', 'a.cpp',
                      env=dict(base, YCXX_NO_DAEMON='1', YCXX_TRACE_ENGINE='0'))
        [failure] = [json.loads(line) for line in blocked.stderr.splitlines()]
        assert blocked.returncode == 2 and "'--watch' needs the daemon" in failure['error'], blocked
        assert "remove '--no-daemon' and unset YCXX_NO_DAEMON, then pass '--daemon'" in failure['error'], blocked
        configured_off = cxx('--watch', '--trace-engine=json', env=dict(base, YCXX_DAEMON='off'))
        assert configured_off.returncode == 2, configured_off
        error = json.loads(configured_off.stderr)['error']
        assert 'YCXX_DAEMON disables the daemon' in error and "help: pass '--daemon'" in error, error

        for front, status in (('cxx', 1), ('build', 2)):
            option = subprocess.run([ycxx, front, '--trace-engine=pretty', '--trace-engine=json'], cwd=scope,
                                    env=base, capture_output=True, text=True, timeout=30)
            assert option.returncode == status and not option.stdout, option
            error = json.loads(option.stderr)['error']
            assert 'unknown trace mode in "--trace-engine=pretty"' in error and "'--trace-engine=json'" in error, error
        os.mkfifo(scope / 'unread.rsp')
        unread = subprocess.run([ycxx, 'cxx', '--trace-engine=pretty', '@unread.rsp', '--trace-engine=json'],
                                cwd=scope, env=base, capture_output=True, text=True, timeout=10)
        assert unread.returncode == 1 and 'unknown trace mode' in json.loads(unread.stderr)['error'], unread

        def ctl(*args):
            return subprocess.run([ycxx, 'ctl', *args], cwd=scope, env=base, capture_output=True, text=True, timeout=60)

        def lines(stderr):
            return [l for l in stderr.splitlines() if l[:2] in ('* ', '~ ', '+ ', '= ', '# ', '. ', '! ') or l.startswith('  ')]

        # The output's name is in its code signature: compare builds of one name.
        cold = cxx('a.cpp', '-o', 'a', env=dict(base, YCXX_NO_DAEMON='1'))
        check(cold.returncode == 0, f'an untraced in-process build: {cold.stderr}')
        untraced = (scope / 'a').read_bytes()

        # `ctl trace` never starts a daemon: one is started by a build of something else first.
        (scope / 'other.cpp').write_text('int main() { return 0; }\n')
        check(cxx('other.cpp', '-o', 'other').returncode == 0, 'a build starts the daemon')
        verbose = cxx('-v', '--trace-engine=json', '-fsyntax-only', 'other.cpp')
        records = [json.loads(line) for line in verbose.stderr.splitlines()]
        assert verbose.returncode == 0 and any('answered by daemon' in record.get('note', '') for record in records), verbose
        w = subprocess.Popen([ycxx, 'ctl', 'trace'], cwd=scope, env=base, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True)
        watchers.append(w)
        hello = w.stdout.readline()
        check(hello.startswith('ycxx: watching'), f'the watcher attaches: {hello}')
        seen = []  # what it prints, drained as it comes, so it never stalls
        drain = threading.Thread(target=lambda: seen.append(w.stdout.read()), daemon=True)
        drain.start()
        first = cxx('--trace-engine', 'a.cpp', '-o', 'a')
        check(first.returncode == 0, f'the cold traced build: {first.stderr}')
        check((scope / 'a').read_bytes() == untraced, 'a traced build writes what an untraced one does')
        check('\x1b[' not in first.stderr, 'no colors on a non-terminal')
        check(any(' executed' in l for l in lines(first.stderr)), 'a cold build executes cells')
        check('Build(a.cpp → a)' in first.stderr and 'Lower(square)' in first.stderr, 'keys read as files and functions')
        tail = first.stderr.rstrip().splitlines()[-3:]
        check(len(tail) == 3 and tail[0].startswith('trace: ') and tail[1].startswith('memory: ') and tail[2].startswith('by kind: '),
              f'the summary ends the stream, with memory and kinds: {tail}')
        check(any(' alloc ' in l and 'retains ' in l for l in lines(first.stderr)), 'executed cells show what they allocate and retain')

        second = cxx('--trace-engine', 'a.cpp', '-o', 'a')
        check(second.returncode == 0, 'the second traced build')
        traced = lines(second.stderr)
        check(not any(' executed' in l for l in traced), f'a second build executes nothing: {traced}')
        check(any(l.startswith('= Build(a.cpp → a) reused') for l in traced), f'a second build reuses its root: {traced}')

        src.write_text(EDITED)
        third = cxx('--trace-engine', 'a.cpp', '-o', 'a')
        check(third.returncode == 0, 'the edited traced build')
        check(any(' cutoff' in l for l in lines(third.stderr)), 'a whitespace edit shows early cutoff')
        check(not any('Lower(square) executed' in l for l in lines(third.stderr)), 'a whitespace edit does not lower again')

        js = cxx('--trace-engine=json', 'a.cpp', '-o', 'a')
        check(js.returncode == 0, f'a JSON trace: {js.stderr[-300:]}')
        try:
            objs = [json.loads(l) for l in js.stderr.splitlines() if l.strip()]
        except ValueError as e:
            objs = []
            fail(f'every line of a JSON trace is JSON: {e}: {js.stderr[:300]}')
        events = [o for o in objs if 'kind' in o]
        check(any(o['kind'] == 'Build' and o['outcome'] in ('reused', 'executed') for o in events), 'the JSON trace has the root')
        check(all({'id', 'parent', 'depth', 'outcome', 'duration_ns', 'worker'} <= o.keys() for o in events), 'each event has its fields')
        check(sum('summary' in o for o in objs) == 1 and sum('exit_status' in o for o in objs) == 1, 'one summary, one exit status')
        # Source spans (#638) cross the daemon's socket, on a build that runs: the unit's cells name
        # its file; square's IR, its definition's lines.
        (scope / 'spans.cpp').write_text(SOURCE)
        sp = cxx('--trace-engine=json', 'spans.cpp', '-o', 'spans')
        sp_events = [json.loads(l) for l in sp.stderr.splitlines() if l.strip().startswith('{"id"')]
        check(any(o['kind'] == 'Tu' and o.get('span', {}).get('file', '').endswith('spans.cpp') for o in sp_events), 'a unit names its file')
        ir = [o for o in sp_events if o['kind'] == 'FunctionIr' and o['key'] == 'square']
        check(ir and ir[0].get('span', {}).get('line') == 1 and ir[0]['span'].get('end_line') == 1 and ir[0]['span'].get('end_column') == 35,
              f'a function names its definition: {ir[:1]}')

        def traced_error(file, where, message, kinds, *options):
            result = cxx('--trace-engine=json', *options, file)
            records = [json.loads(l) for l in result.stderr.splitlines() if l.strip()]
            expected = f'{where}: error: {message}'
            check(result.returncode == 1 and any(expected in o.get('diagnostics', '') for o in records),
                  f'the compiler reports {expected}')
            for kind in kinds:
                details = [o['errors'] for o in records if o.get('kind') == kind and 'errors' in o]
                check(bool(details) and all(expected in text or f'{where}: {message}' in text for text in details),
                      f'{kind} details report {where}: {message}; got {details}')

        diagnostic = scope / 'diagnostic.cpp'
        missing = "use of undeclared identifier 'missing'"
        diagnostic.write_bytes(b'/*   */\r\nint f() {\r\n  return missing;\r\n}\r\n')
        traced_error('./diagnostic.cpp', './diagnostic.cpp:3:10', missing, ('Build', 'TuFront'), '-fsyntax-only')
        # Same token byte offsets after this edit, but two more lines in the compiler's source.
        diagnostic.write_bytes(b'/*\n\n */\r\nint f() {\r\n  return missing;\r\n}\r\n')
        traced_error('./diagnostic.cpp', './diagnostic.cpp:5:10', missing, ('Build', 'TuFront'), '-fsyntax-only')

        warning_source = "int value = 'az';"
        (scope / 'promoted.cpp').write_text(warning_source + '\n')
        warning_message = 'multicharacter literal has an implementation-defined value'

        def warning_trace(*flags, env=daemon):
            result = cxx('--trace-engine=json', '-ffreestanding', '-fsyntax-only', *flags, 'promoted.cpp', env=env)
            records = [json.loads(line) for line in result.stderr.splitlines() if line.strip()]
            final = next(o for o in records if 'exit_status' in o)
            check(result.returncode == final['exit_status'], f'JSON status agrees with exit status: {final}')
            return final, {o['kind']: o for o in records if o.get('kind') in ('Build', 'TuFront')}

        def check_promotion(final, events, kinds):
            expected = f'promoted.cpp:1:13: error: {warning_message}'
            check(final['exit_status'] == 1 and expected in final.get('diagnostics', ''), f'promoted warning fails: {final}')
            for kind in kinds:
                detail = events.get(kind, {}).get('errors', '')
                check(expected in detail and warning_source in detail and '^~~~' in detail and '[lex.ccon]' in detail,
                      f'{kind} shows the promoted warning and its range: {detail!r}')

        final, events = warning_trace('-Werror', env=dict(base, YCXX_NO_DAEMON='1'))
        check_promotion(final, events, ('Build', 'TuFront'))
        final, events = warning_trace()
        check(final['exit_status'] == 0 and f'warning: {warning_message}' in final.get('diagnostics', ''),
              f'the same source compiles with a warning: {final}')
        check(all('errors' not in event for event in events.values()), 'an ordinary warning is not an error origin')
        final, events = warning_trace('-Werror')
        check(events.get('Build', {}).get('outcome') == 'reused', 'promotion reuses the same build')
        check_promotion(final, events, ('Build',))
        final, events = warning_trace('-Werror', '-Wno-multichar')
        check(final['exit_status'] == 0 and not final.get('diagnostics'), f'suppression applies before promotion: {final}')
        check(events.get('Build', {}).get('outcome') == 'reused' and 'errors' not in events.get('Build', {}),
              'a cached warning is no longer an error origin when suppressed')

        (scope / 'width.cpp').write_text('#define WIDTH 8\nstruct Register {\n  unsigned char channel : (6 + 6);\n'
                                         '  unsigned char : (7 + 5);\n  unsigned char macro_last : 1 + WIDTH;\n'
                                         '  unsigned char macro_first : WIDTH + 1;\n'
                                         '#define CALL_WIDTH(n) WIDTH\n  unsigned char call : 1 + CALL_WIDTH(8);\n};\n')
        width_flags = ('--trace-engine=json', '-ffreestanding', '-fcompat=gcc', '-Werror', '-fsyntax-only', 'width.cpp')
        for kinds in (('Build', 'TuFront'), ('Build',)):
            width_report = cxx(*width_flags)
            records = [json.loads(line) for line in width_report.stderr.splitlines() if line.strip()]
            final = next(o['diagnostics'] for o in records if 'exit_status' in o)
            check(width_report.returncode == 1 and 'width.cpp:3:27: error:' in final and 'width.cpp:4:19: error:' in final
                  and final.count('12 bits requested, the type has 8 bits') == 2
                  and final.count('^~~~~~~\n') == 2 and 'help: use a width of 8 bits or less' in final and '[class.bit]' in final,
                  f'the warning reports both excessive width expressions: {final!r}')
            check('width.cpp:5:30: error:' in final and 'width.cpp:6:31: error:' in final
                  and final.count('9 bits requested, the type has 8 bits') == 3 and final.count('^~~~~~~~~\n') == 2,
                  f'the warning shows both authored ranges with macro endpoints: {final!r}')
            check('width.cpp:8:24: error:' in final and '1 + CALL_WIDTH(8)' in final
                  and '^' + '~' * (len('1 + CALL_WIDTH(8)') - 1) + '\n' in final,
                  f'the warning includes the closing parenthesis of the function-like macro: {final!r}')
            for kind in kinds:
                check(any(o.get('kind') == kind and o.get('errors') == final for o in records),
                      f'{kind} shows the same width diagnostic on the trace')

        header = scope / 'diagnostic.h'
        diagnostic.write_text('#include "diagnostic.h"\n')
        header.write_text('\ninline int f() {\n  return missing;\n}\n')
        traced_error('diagnostic.cpp', './diagnostic.h:3:10', missing, ('Build', 'TuFront'), '-fsyntax-only')
        header.write_text('\n#include "no-such-header.h"\n')
        traced_error('diagnostic.cpp', './diagnostic.h:2:10',
                     'no readable header was found in the include search path: "no-such-header.h"',
                     ('Build', 'TuFront', 'Pp'), '-fsyntax-only')
        # A malformed pasted token can be wider than the header text in which it originated.
        header.write_text('#define A 0')
        diagnostic.write_text('#include "diagnostic.h"\n#define P(a,b) a##b\n#define Q(a,b) P(a,b)\n'
                              'int k=Q(A,777777777777777777777789);\n')
        traced_error('diagnostic.cpp', './diagnostic.h:1:12', 'invalid preprocessing number',
                     ('Build', 'TuFront', 'Pp'), '-fsyntax-only')
        diagnostic.write_text('#include "diagnostic.h"\n')
        signature = '__int128 f(__int128 x, ...)'
        definition = signature + ' {\n  return x;\n}\n'
        abi_error = 'x86-64 System V ABI: 128-bit integers in variadic functions are unsupported'
        abi_help = 'help: use a non-variadic signature for the 128-bit value'
        abi_flags = ('--target=x86_64-pc-linux-gnu', '-ffreestanding', '-c', 'diagnostic.cpp')

        def abi_report(headline, excerpt, underline, kinds, env=daemon):
            result = cxx('--trace-engine=json', *abi_flags, env=env)
            records = [json.loads(line) for line in result.stderr.splitlines() if line.strip()]
            final = next(o['diagnostics'] for o in records if 'exit_status' in o)
            check(result.returncode == 1 and all(part in final for part in (headline, excerpt, underline, abi_help)),
                  f'the final ABI diagnostic explains the written source: {final!r}')
            for kind in kinds:
                events = [o for o in records if o.get('kind') == kind and 'errors' in o]
                check(bool(events) and all(o['errors'] == final for o in events),
                      f'{kind} uses the same ABI diagnostic: {[o["errors"] for o in events]!r}')
                if kind == 'Lower':
                    check(any(o.get('value') == final for o in events) and
                          all('value' not in o or o['value'] == final for o in events),
                          f'Lower displays the ABI diagnostic without a second error prefix: {events!r}')
            return final

        for comment, line in (('/*   */\n', 2), ('/*\n\n */\n', 4)):
            header.write_text(comment + definition)
            headline = f'./diagnostic.h:{line}:1: error: {abi_error}'
            underline = '    | ^' + '~' * (len(signature) - 1) + '\n'
            kinds = ('Build', 'Tu', 'Lower')
            cold = abi_report(headline, signature, underline, kinds, env=dict(base, YCXX_NO_DAEMON='1'))
            resident = abi_report(headline, signature, underline, kinds)
            reused = abi_report(headline, signature, underline, ('Build',))
            check(cold == resident == reused, 'cold, resident and reused ABI reports agree after the header edit')

        plain_abi = cxx(*abi_flags, env=dict(base, YCXX_NO_DAEMON='1'))
        check(plain_abi.returncode == 1 and plain_abi.stderr == cold, 'the ABI trace matches plain stderr')
        streamed_abi = cxx('--trace-engine=stream', *abi_flags, env=dict(base, YCXX_NO_DAEMON='1'))
        stream_lines = streamed_abi.stderr.splitlines()
        origins = [i for i, line in enumerate(stream_lines)
                   if 'Lower(f) executed' in line and line.endswith('← error here')]
        check(streamed_abi.returncode == 1 and len(origins) == 1,
              f'the ABI stream identifies one Lower error origin: {streamed_abi.stderr}')
        if len(origins) == 1:
            expected = plain_abi.stderr.splitlines()
            first = origins[0] + 1
            report = stream_lines[first:first + len(expected)]
            margin = ' ' * (len(report[0]) - len(report[0].lstrip(' '))) if report else ''
            check([line.removeprefix(margin) for line in report] == expected,
                  'the Lower stream error origin includes the complete ABI diagnostic')

        call = 'receive(x, 7)'
        header.write_text('__int128 receive(__int128, ...);\n__int128 caller(__int128 x) {\n  return ' + call + ';\n}\n')
        abi_report('./diagnostic.h:3:10: error: x86-64 System V ABI: call: 128-bit integers', call,
                   '    |          ^' + '~' * (len(call) - 1) + '\n', ('Build', 'Tu', 'Lower'))
        header.write_text('__int128 receive(__int128, int);\n__int128 caller(__int128 x) {\n  return ' + call + ';\n}\n')
        supported = cxx(*abi_flags)
        check(supported.returncode == 0 and not supported.stderr, f'the fixed signature compiles: {supported.stderr}')

        indirect = 'get()(x, 7)'
        header.write_text('using Callback = __int128 (*)(__int128, ...);\nCallback get();\n'
                          '__int128 caller(__int128 x) {\n  return ' + indirect + ';\n}\n')
        abi_report('./diagnostic.h:4:10: error: x86-64 System V ABI: call: 128-bit integers', indirect,
                   '    |          ^' + '~' * (len(indirect) - 1) + '\n', ('Build', 'Tu', 'Lower'))
        missing_inputs = ('absent.cpp', './also-absent.cpp')
        (scope / 'readable.cpp').write_text('int value = undeclared;\n')
        args = ('-ffreestanding', '-fsyntax-only', missing_inputs[0], 'readable.cpp', missing_inputs[1])
        absent = cxx('--trace-engine=json', *args)
        records = [json.loads(l) for l in absent.stderr.splitlines() if l.strip()]
        detail = next((o.get('errors', '') for o in records if o.get('kind') == 'Build'), '')
        expected = [f"ycxx: error: cannot read '{path}'" for path in missing_inputs]
        check(absent.returncode == 1 and all(line in detail.splitlines() for line in expected),
              f'the trace identifies each unreadable input: {detail}')
        check("readable.cpp:1:13: error: use of undeclared identifier 'undeclared'" in detail,
              f'the trace still reports errors from readable inputs: {detail}')

        cold = cxx(*args, env=dict(base, YCXX_NO_DAEMON='1'))
        resident = cxx(*args)
        check(cold.returncode == resident.returncode == 1 and cold.stderr == resident.stderr and
              all(line in cold.stderr.splitlines() for line in expected),
              f'cold and resident builds name the same unreadable inputs: {cold.stderr} / {resident.stderr}')
        pp = cxx('-E', *missing_inputs)
        check(pp.returncode == 1 and pp.stderr.splitlines() == expected,
              f'preprocessor-only diagnostics use the same headline: {pp.stderr}')

        st = ctl('status')
        fields = dict(l.split(': ', 1) for l in st.stdout.splitlines() if ': ' in l and not l.startswith('retained_by_kind'))
        check(st.returncode == 0 and all(int(fields.get(f, '-1')) > 0 for f in ('memory_current', 'memory_peak', 'memory_allocated', 'allocations')),
              f'ctl status has the daemon\'s memory: {st.stdout[-600:]}')
        check(int(fields.get('memory_retained', '0')) > 0 and int(fields.get('memory_current', '0')) - int(fields.get('memory_retained', '0'))
              == int(fields.get('memory_unattributed', '-1')), 'retained and unattributed add up to the current bytes')
        check(any(l.startswith('retained_by_kind: Pp ') for l in st.stdout.splitlines()), f'and what each kind retains: {st.stdout[-600:]}')
        src.write_text(SOURCE.replace('x * x', 'x * x * 3'))
        js2 = cxx('--trace-engine=json', 'a.cpp', '-o', 'a')
        values = [json.loads(l) for l in js2.stderr.splitlines() if '"value"' in l]
        check(any(v['kind'] == 'FunctionIr' and 'mul' in v['value'] for v in values), 'a re-run function shows its IR')
        # The memory schema (docs/TRACE.md), on a build that re-runs cells.
        objs = [json.loads(l) for l in js2.stderr.splitlines() if l.strip()]
        events = [o for o in objs if 'kind' in o]
        mem_fields = ('alloc_bytes', 'allocs', 'peak_bytes', 'retained_bytes', 'incl_alloc_bytes', 'incl_retained_bytes')
        check(all(all(isinstance(o.get(f), int) for f in mem_fields) for o in events), 'each event has its memory fields, as integers')
        check(all(o['incl_alloc_bytes'] >= o['alloc_bytes'] >= 0 and o['allocs'] >= 0 for o in events), 'a subtree allocates at least its root')
        check(all(o['alloc_bytes'] == 0 for o in events if o['outcome'] == 'reused'), 'a reuse allocates nothing')
        summary = next((o['summary'] for o in objs if 'summary' in o), {})
        memory = summary.get('memory', {})
        check(all(isinstance(memory.get(f), int) for f in ('alloc_bytes', 'allocs', 'retained_bytes', 'process_current_bytes', 'process_peak_bytes')),
              f'the summary has the build\'s memory: {memory}')
        check(memory.get('process_peak_bytes', 0) >= memory.get('process_current_bytes', 1) > 0, 'the process peak is at least its current bytes')
        check(memory.get('alloc_bytes', 0) > 0 and memory.get('alloc_bytes') == sum(o['alloc_bytes'] for o in events),
              'the summary sums the events\' allocations')
        kinds = summary.get('kinds', [])
        check(all({'kind', 'executions', 'alloc_bytes', 'allocs', 'peak_bytes', 'retained_bytes'} <= k.keys() for k in kinds),
              f'each kind has its fields: {kinds[:2]}')
        check(sum(k['alloc_bytes'] for k in kinds) == memory.get('alloc_bytes'), 'the kinds add up to the build')
        check([k['alloc_bytes'] for k in kinds] == sorted((k['alloc_bytes'] for k in kinds), reverse=True), 'most allocated first')
        src.write_text(EDITED)

        bad = cxx('--trace-engine=sideways', 'a.cpp')
        check(bad.returncode == 1 and 'unknown trace mode' in bad.stderr, 'an unknown mode is an error')

        # --watch: a build, then one per change of a file the build read.
        (scope / 'k.h').write_text('inline int k() { return 1; }\n')
        src.write_text('#include "k.h"\n' + SOURCE.replace('- 9', '- 8 - k()'))
        wp = subprocess.Popen([ycxx, 'cxx', target, '--watch', '--trace-engine', 'a.cpp', '-o', 'w'], cwd=scope, env=daemon,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        watchers.append(wp)
        log = []
        threading.Thread(target=lambda: log.extend(iter(wp.stderr.readline, '')), daemon=True).start()

        def wait_for(what, times=1, timeout=60):
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                if sum(what in l for l in list(log)) >= times:
                    return True
                time.sleep(0.1)
            return False

        check(wait_for('ycxx: watching '), f'--watch builds once and waits: {"".join(log)[-400:]}')
        check(any('ycxx: watching' in l and 'k.h' in l for l in log), 'it lists the header it watches')
        (scope / 'unrelated.txt').write_text('x')
        time.sleep(2)
        check(not any('── build 2' in l for l in log), 'a file no build read starts no build')
        (scope / 'k.h').write_text('inline int k() { return 0; }\n')
        check(wait_for('── build 2'), f'a header the build read starts a build: {"".join(log)[-400:]}')
        check(wait_for('trace: ', times=2), 'the rebuild is traced')
        second = ''.join(log[next(i for i, l in enumerate(log) if '── build 2' in l):])
        check('Lower(k) executed' in second or 'FunctionIr(k) executed' in second, f'k is built again: {second[:600]}')
        # An edit that another client's build applies first still starts a build here.
        check(wait_for('ycxx: watching ', times=2), 'the rebuild waits again')
        (scope / 'k.h').write_text('inline int k() { return 1; }\n')
        other = cxx('a.cpp', '-o', 'other')
        check(other.returncode == 0, 'another client builds meanwhile')
        check(wait_for('── build 3'), 'an edit another request applied is not lost')
        wp.kill()
        wp.wait(timeout=20)

        # A stalled watcher: `ctl trace` writing into a pipe nobody reads, so it stops reading too.
        stalled = subprocess.Popen([ycxx, 'ctl', 'trace'], cwd=scope, env=base, stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL)
        watchers.append(stalled)
        time.sleep(0.5)
        t0 = time.monotonic()
        for i in range(40):
            src.write_text(SOURCE.replace('9', str(9 + i)))  # every build executes something
            r = cxx('a.cpp', '-o', 'a')
            check(r.returncode == 0, f'build {i} beside a stalled watcher')
        check(time.monotonic() - t0 < 120, 'a stalled watcher does not slow builds down')

        r = ctl('shutdown')
        check(r.returncode == 0, f'shutdown: {r.stderr}')
        try:
            w.wait(timeout=20)
        except subprocess.TimeoutExpired:
            fail('the reading watcher outlived the daemon')
        # The stalled one is blocked on its own stdout; the daemon must have stopped anyway.
        deadline = time.monotonic() + 20
        while ctl('status').returncode == 0 and time.monotonic() < deadline:
            time.sleep(0.2)
        check(ctl('status').returncode != 0, 'a stalled watcher does not keep the daemon alive')
        drain.join(timeout=20)
        out = ''.join(seen)
        requests = [line for line in out.splitlines() if line.startswith('── #')]
        for output in ('a', 'w'):
            command = f'cxx {target} a.cpp -o {output}'
            check(any(line.endswith(' ' + command) for line in requests),
                  f'the watcher shows {command}: {requests[:5]}')
        check('Build(a.cpp → a)' in out and 'trace: ' in out, 'the watcher shows the events and each summary')
        check('the daemon has gone' in out, 'the watcher says the daemon went')
    finally:
        for p in watchers:
            if p.poll() is None:
                p.kill()
        subprocess.run([ycxx, 'ctl', 'shutdown'], cwd=scope, env=base, capture_output=True, timeout=60)
        shutil.rmtree(scope, ignore_errors=True)
        shutil.rmtree(runtime, ignore_errors=True)
    if failures:
        print(f'daemon.trace: {len(failures)} failed', file=sys.stderr)
        return 1
    print('daemon.trace: all passed')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
