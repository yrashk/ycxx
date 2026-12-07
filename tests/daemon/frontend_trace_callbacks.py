"""Placed front-end reports survive fresh and reused trace error callbacks."""

import json
import os
import re
import sys

from diagnostics import CALL, HEADER, terminal
from process import Env
from trace_tui import Tui, plain_lines


def check_failed_trace(env, flags, cold_kind, colors):
    scope = env.scope.resolve()
    status, stdout, report = env.cxx(flags, scope, env.cold)
    assert status == 1 and not stdout and b'\x1b' not in report, report
    assert env.cxx(flags, scope, env.daemon) == (status, stdout, report)
    status, colored = terminal(env, flags)
    labels = {'1;31': 'error', '1;36': 'note', '1;32': 'help'}
    assert status == 1 and all(f'\x1b[{color}m{labels[color]}'.encode() in colored for color, _ in colors), colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

    plain = report.decode()
    expected_lines = [line for line in plain.splitlines() if line]
    for execution, kind, outcome, marker in (
        (env.cold, cold_kind, 'executed', '● executed'),
        (env.daemon, 'Build', 'reused', '○ reused'),
    ):
        status, stdout, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
        assert status == 1 and not stdout and b'\x1b' not in stderr, stderr
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        [summary] = [record for record in records if 'exit_status' in record]
        assert (origin['kind'], origin['outcome'], origin['errors']) == (kind, outcome, plain), origin
        assert summary == {'exit_status': 1, 'diagnostics': plain}, summary

        status, stdout, stderr = env.cxx(['--trace-engine=stream', *flags], scope, execution)
        assert status == 1 and not stdout and b'\x1b' not in stderr, stderr
        lines = stderr.decode().splitlines()
        [index] = [i for i, line in enumerate(lines) if f'{kind}(' in line and outcome in line and '← error here' in line]
        details = lines[index + 1:index + 1 + len(expected_lines)]
        indentation = details[0][:len(details[0]) - len(details[0].lstrip())]
        assert [line.removeprefix(indentation) for line in details] == expected_lines, lines

        trace = Tui(env.ycxx, scope, dict(execution, TERM='xterm-256color', NO_COLOR=''), size=(50, 440),
                    command=['cxx', '--trace-engine=interactive', *flags])

        def shows_report(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            rows = [row.strip() for row in plain_lines(pane)]
            return (kind in rows and marker in rows
                    and all(any(message in row and f'\x1b[{color}m' in row for row in pane)
                            for color, message in colors))

        try:
            assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
            trace.send(b'x')
            assert trace.read_until(shows_report, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
    return plain


def check_frontend_callbacks(env):
    scope = env.scope.resolve()
    (scope / 'number.hpp').write_text(HEADER, encoding='utf-8')
    source = scope / 'call.cpp'
    source.write_text(CALL, encoding='utf-8')
    flags = ['-ffreestanding', '-fsyntax-only', source.name]
    colors = (('1;31', "no matching function for call to 'twice'"),
              ('1;36', "constraint 'Number<Point>' is not satisfied"),
              ('1;32', 'help: pass a type'))
    check_failed_trace(env, flags, 'TuFront', colors)
    source.write_text(CALL.replace('twice(Point{})', 'twice(2)'), encoding='utf-8')
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')


if __name__ == '__main__':
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        check_frontend_callbacks(env)
    finally:
        env.close()
