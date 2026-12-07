"""Check readable names in native and checked-policy link diagnostics on ELF and Mach-O."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from diagnostics import POLICIES_INCLUDE
from process import Env
from trace_tui import Tui, plain_lines


DECLARATIONS = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Send;
using Network = fx::set<Send>;
using NoEffects = fx::set<>;
namespace outbound {
int publish(int) noexcept;
int publish(double) noexcept;
}
extern "C" int Z3foov(int) noexcept;
using PublishInt = int (*)(int) noexcept;
'''

CALLER = '''\
#include "policy.hpp"
int run() noexcept { return outbound::publish(1) + Z3foov(2); }
int main() { return run() != 3; }
using Caller = fx::use_policy<fx::bound<PublishInt, static_cast<PublishInt>(&outbound::publish), Network>,
                              fx::bound<decltype(&Z3foov), &Z3foov, Network>,
                              fx::bound<decltype(&run), &run, Network>>;
'''

PROVIDER = '''\
#include "policy.hpp"
int outbound::publish(int n) noexcept { return n; }
int outbound::publish(double) noexcept { return 7; }
int Z3foov(int n) noexcept { return n; }
using Provider = fx::use_policy<fx::bound<PublishInt, static_cast<PublishInt>(&outbound::publish), NoEffects>,
                                fx::bound<decltype(&Z3foov), &Z3foov, NoEffects>>;
'''


def check_link_stream(streamed, expected):
    assert streamed.returncode == 1 and not streamed.stdout, streamed
    rows = streamed.stderr.splitlines()
    [origin] = [index for index, row in enumerate(rows)
                if 'Link(app) executed' in row and row.endswith('← error here')]
    expected_lines = expected.splitlines()
    assert [row.lstrip() for row in rows[origin + 1:origin + 1 + len(expected_lines)]] == expected_lines, streamed


def check_link(ycxx, scope, target, link_options, prefix):
    env = dict(os.environ, TERM='xterm-256color', YCXX_THREADS='2')
    env.pop('NO_COLOR', None)
    options = ['cxx', '--no-daemon', f'--target={target}', '-fcheck-policies', '-I', str(POLICIES_INCLUDE)]

    def invoke(*args):
        return subprocess.run([ycxx, *options, *args], cwd=scope, env=env, text=True,
                              capture_output=True, timeout=30)

    for name in ('caller', 'provider'):
        compiled = invoke('-c', name + '.cpp', '-o', name + '.o')
        assert compiled.returncode == 0, compiled.stderr
    inputs = [*link_options, 'caller.o', 'provider.o', '-o', 'app']
    plain = invoke(*inputs)
    assert plain.returncode == 1 and not plain.stdout, plain
    for symbol in ('outbound::publish(int)', prefix + 'Z3foov'):
        assert f"caller.o: verified effect bound '{symbol}' has no matching guarantee in provider.o" in plain.stderr, plain
    assert 'publish(double)' not in plain.stderr and '_ZN8outbound7publishEi' not in plain.stderr, plain

    traced = invoke(*inputs, '--trace-engine=json')
    assert traced.returncode == 1 and not traced.stdout, traced
    events = [json.loads(line) for line in traced.stderr.splitlines()]
    [link] = [event for event in events if event.get('kind') == 'Link' and event.get('error_here')]
    assert link['errors'] == plain.stderr, (link, plain)
    check_link_stream(invoke(*inputs, '--trace-engine=stream'), plain.stderr)

    terminal = Tui(ycxx, scope, env, size=(42, 280), command=[*options, *inputs, '--trace-engine=interactive'])

    def shows_policy_mismatch(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return ('Link' in [row.strip() for row in plain_lines(pane)]
                and any('\x1b[1;31m' in row and 'outbound::publish(int)' in row
                        and 'has no matching guarantee in provider.o' in row for row in pane))

    try:
        assert terminal.read_until(lambda output: b'the build has ended' in output
                                   and output.endswith(b'\x1b[?25l'), timeout=15)
        before = len(terminal.out)
        terminal.send(b'x')
        assert terminal.read_until(lambda output: len(output) > before and output.endswith(b'\x1b[?25l')
                                   and shows_policy_mismatch(output), timeout=15), plain_lines(terminal.last_frame())
    finally:
        terminal.send(b'q')
        status, cooked = terminal.wait()
        os.close(terminal.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
    assert not (scope / 'app').exists()

    # Keep the record's shape intact while giving its required symbol a malformed mangling.
    mangled = f'{prefix}_ZN8outbound7publishEi'.encode()
    fallback = prefix.encode() + b'_Z' + b'!' * (len(mangled) - len(prefix) - 2)
    caller = (scope / 'caller.o').read_bytes()
    assert caller.count(b'.' + mangled) == 1
    (scope / 'mangled.o').write_bytes(caller.replace(b'.' + mangled, b'.' + fallback))
    failed = invoke(*link_options, 'mangled.o', 'provider.o', '-o', 'app')
    assert failed.returncode == 1 and not failed.stdout and not (scope / 'app').exists(), failed
    assert f"mangled.o: verified effect bound '{fallback.decode()}' requires one strong definition" in failed.stderr, failed


def check_native_link(world, target, link_options, prefix):
    ycxx, scope = world.ycxx, world.scope.resolve()
    env = dict(world.cold, TERM='xterm-256color', YCXX_THREADS='2')
    env.pop('NO_COLOR', None)
    options = ['cxx', f'--target={target}']

    def invoke(*args, resident=False):
        return subprocess.run([ycxx, *options, *args], cwd=scope, env=world.daemon if resident else env,
                              encoding='utf-8', capture_output=True, timeout=30)

    def compile_pair(definition):
        for name, source in (('first', definition + '\nint main() { return 0; }\n'), ('second', definition)):
            (scope / (name + '.cpp')).write_text(source)
            compiled = invoke('-ffreestanding', '-c', name + '.cpp', '-o', name + '.o')
            assert compiled.returncode == 0, compiled.stderr

    compile_pair('namespace outbound { int publish(int n) noexcept { return n; } }\n')
    args = [*link_options, 'first.o', 'second.o', '-o', 'app']
    identity = f"{prefix}_ZN8outbound7publishEi"
    linker_name = identity if prefix else f"'{identity}'"
    duplicate = f"duplicate symbol 'outbound::publish(int)' (linker name {linker_name}) in first.o and second.o"
    plain = invoke(*args)
    assert plain.returncode == 1 and not plain.stdout and not (scope / 'app').exists(), plain
    assert duplicate in plain.stderr, plain

    def check_json(expected, *link_args, resident=False, kind='Link'):
        traced = invoke(*link_args, '--trace-engine=json', '-fcolor-diagnostics', resident=resident)
        assert traced.returncode == 1 and not traced.stdout, traced
        events = [json.loads(line) for line in traced.stderr.splitlines()]
        [origin] = [event for event in events if event.get('error_here')]
        [final] = [event for event in events if 'exit_status' in event]
        assert origin['kind'] == kind and origin['errors'] == final['diagnostics'] == expected, (origin, final, expected)
        if kind == 'Build':
            assert origin['outcome'] == 'reused', origin
        assert final['exit_status'] == 1, final

    assert '\x1b' not in plain.stderr, plain
    check_link_stream(invoke(*args, '--trace-engine=stream'), plain.stderr)
    check_json(plain.stderr, *args)
    check_json(plain.stderr, *args, resident=True)
    check_json(plain.stderr, *args, resident=True, kind='Build')

    direct = Tui(ycxx, scope, env, command=[*options, *args])
    try:
        status, cooked = direct.wait()
    finally:
        os.close(direct.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
    assert b'\x1b[1;31merror' in direct.out and plain.stderr.rstrip() in '\n'.join(
        plain_lines(direct.out.decode().splitlines())), direct.out

    red_report = re.compile(r'\x1b\[1;31m[^\x1b]*' + re.escape(duplicate) + r'[^\x1b]*\x1b\[0m')
    resident_terminal = dict(world.daemon, TERM='xterm-256color', NO_COLOR='')
    for kind, settings in (('Link', env), ('Build', resident_terminal)):
        terminal = Tui(ycxx, scope, settings, size=(42, 380), command=[*options, *args, '--trace-engine=interactive'])

        def shows_duplicate(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            rows = [row.strip() for row in plain_lines(pane)]
            return (kind in rows and (kind != 'Build' or '○ reused' in rows)
                    and any(red_report.search(row) for row in pane))

        try:
            assert terminal.read_until(lambda output: b'the build has ended' in output and output.endswith(b'\x1b[?25l'), timeout=15)
            before = len(terminal.out)
            terminal.send(b'x')
            assert terminal.read_until(lambda output: len(output) > before and output.endswith(b'\x1b[?25l')
                                       and shows_duplicate(output), timeout=15), plain_lines(terminal.last_frame())
        finally:
            terminal.send(b'q')
            status, cooked = terminal.wait()
            os.close(terminal.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    compile_pair('extern "C" int Z3foov(int n) noexcept { return n; }\n')
    plain = invoke(*args)
    assert plain.returncode == 1 and not plain.stdout and not (scope / 'app').exists(), plain
    c_symbol = prefix + 'Z3foov' if prefix else "'Z3foov'"
    assert f'duplicate symbol {c_symbol}' in plain.stderr and 'linker name' not in plain.stderr, plain

    # Foreign object symbol tables can contain terminal controls and non-UTF-8 bytes.
    original = prefix.encode() + b'Z3foov\0'
    malformed = prefix.encode() + b'Z\x1b\xffoov\0'
    assert len(original) == len(malformed)
    for name in ('first', 'second'):
        contents = (scope / (name + '.o')).read_bytes()
        assert original in contents
        (scope / ('raw-' + name + '.o')).write_bytes(contents.replace(original, malformed))
    raw_args = [*link_options, 'raw-first.o', 'raw-second.o', '-o', 'app']
    raw = invoke(*raw_args)
    assert raw.returncode == 1 and not raw.stdout and not (scope / 'app').exists(), raw
    assert r'Z\u{1b}\xffoov' in raw.stderr and '\x1b' not in raw.stderr, raw
    check_json(raw.stderr, *raw_args)

    if not prefix:
        # JSON must preserve literal filename bytes while omitting renderer styling.
        named = 'second-\x1b[31m.o'
        (scope / named).write_bytes((scope / 'second.o').read_bytes())
        name_args = [*link_options, 'first.o', named, '-o', 'app']
        named_failure = invoke(*name_args)
        assert named_failure.returncode == 1 and f"duplicate symbol {c_symbol} in first.o and {named}" in named_failure.stderr, named_failure
        check_json(named_failure.stderr, *name_args)
        check_json(named_failure.stderr, *name_args, resident=True)

        # The earlier input is newly displayed. A terminal control in its name stays visible as text.
        earlier = 'first-\x1b[31m.o'
        (scope / earlier).write_bytes((scope / 'first.o').read_bytes())
        earlier_args = [*link_options, earlier, 'second.o', '-o', 'app']
        earlier_failure = invoke(*earlier_args)
        assert earlier_failure.returncode == 1 and r'first-\u{1b}[31m.o' in earlier_failure.stderr, earlier_failure
        assert '\x1b' not in earlier_failure.stderr, earlier_failure
        check_json(earlier_failure.stderr, *earlier_args)

        displayed = r'first-\u{1b}[31m.o'
        (scope / displayed).write_bytes((scope / 'second.o').read_bytes())
        colliding_labels = [*link_options, earlier, displayed, '-o', 'app']
        collision = invoke(*colliding_labels)
        assert collision.returncode == 1 and f'in {displayed} (input #1) and {displayed} (input #2)' in collision.stderr, collision
        check_json(collision.stderr, *colliding_labels)

        # PARITY: by design: Linux filesystems can preserve raw non-UTF-8 filename bytes.
        if sys.platform == 'linux':
            escaped = r'input-\xff.o'
            raw_name = os.fsdecode(b'input-\xff.o')
            for name, source in ((escaped, 'first.o'), (raw_name, 'second.o')):
                (scope / name).write_bytes((scope / source).read_bytes())
            expected = f"ycxx: error: duplicate symbol {c_symbol} in {escaped} (input #1) and {escaped} (input #2)\n"
            for left, right in ((raw_name, escaped), (escaped, raw_name)):
                byte_names = [*link_options, left, right, '-o', 'app']
                raw_report = subprocess.run([ycxx, *options, *byte_names], cwd=scope, env=env,
                                            capture_output=True, timeout=30)
                second_spelling = os.fsencode(right)
                assert raw_report.returncode == 1 and not raw_report.stdout, raw_report
                assert (f'in {escaped} (input #1) and '.encode() + second_spelling + b' (input #2)') in raw_report.stderr, raw_report
                check_json(expected, *byte_names)
                check_json(expected, *byte_names, resident=True)
                check_json(expected, *byte_names, resident=True, kind='Build')

            byte_names = [*link_options, escaped, raw_name, '-o', 'app']
            for kind, settings in (('Link', env), ('Build', resident_terminal)):
                terminal = Tui(ycxx, scope, settings, size=(42, 380),
                               command=[*options, *byte_names, '--trace-engine=interactive'])

                def identifies_both_inputs(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    rows = [line.strip() for line in plain_lines(pane)]
                    return (kind in rows and (kind != 'Build' or '○ reused' in rows)
                            and any('\x1b[1;31m' in row and 'duplicate symbol' in row
                                    and '(input #1)' in row and '(input #2)' in row for row in pane))

                try:
                    assert terminal.read_until(lambda out: b'the build has ended' in out and out.endswith(b'\x1b[?25l'), timeout=15)
                    terminal.send(b'x')
                    assert terminal.read_until(identifies_both_inputs, timeout=15), plain_lines(terminal.last_frame())
                finally:
                    terminal.send(b'q')
                    status, cooked = terminal.wait()
                    os.close(terminal.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    (scope / 'missing.cpp').write_text('namespace outbound { int publish(int) noexcept; }\n'
                                      'extern "C" int use() { return outbound::publish(1); }\n'
                                      'int main() { return use(); }\n')
    missing_flags = ['-shared', '-fPIC', '-nostdlib'] if prefix else link_options
    missing_output = 'libmissing.dylib' if prefix else 'missing'
    missing = invoke('-ffreestanding', *missing_flags, 'missing.cpp', '-o', missing_output)
    assert missing.returncode == 1 and not missing.stdout and not (scope / missing_output).exists(), missing
    assert f"undefined symbol 'outbound::publish(int)' (linker name {linker_name})" in missing.stderr, missing
    assert 'missing.o' in missing.stderr, missing
    check_json(missing.stderr, '-ffreestanding', *missing_flags, 'missing.cpp', '-o', missing_output)


def main():
    ycxx = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='ycxx-policy-link-') as directory:
        scope = Path(directory).resolve()
        (scope / 'policy.hpp').write_text(DECLARATIONS)
        (scope / 'caller.cpp').write_text(CALLER)
        (scope / 'provider.cpp').write_text(PROVIDER)
        check_link(ycxx, scope, 'x86_64-linux-gnu', ['-nostdlib'], '')
        check_link(ycxx, scope, 'arm64-apple-darwin', [], '_')
    world = Env(ycxx)
    try:
        world.daemon['YCXX_THREADS'] = '2'
        check_native_link(world, 'x86_64-linux-gnu', ['-nostdlib'], '')
        check_native_link(world, 'arm64-apple-darwin', [], '_')
    finally:
        world.close()


if __name__ == '__main__':
    main()
