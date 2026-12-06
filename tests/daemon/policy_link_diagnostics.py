"""Check readable names in linked policy contract diagnostics on ELF and Mach-O."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from diagnostics import POLICIES_INCLUDE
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
extern "C" int native_send(int) noexcept;
using PublishInt = int (*)(int) noexcept;
'''

CALLER = '''\
#include "policy.hpp"
int run() noexcept { return outbound::publish(1) + native_send(2); }
int main() { return run() != 3; }
using Caller = fx::use_policy<fx::bound<PublishInt, static_cast<PublishInt>(&outbound::publish), Network>,
                              fx::bound<decltype(&native_send), &native_send, Network>,
                              fx::bound<decltype(&run), &run, Network>>;
'''

PROVIDER = '''\
#include "policy.hpp"
int outbound::publish(int n) noexcept { return n; }
int outbound::publish(double) noexcept { return 7; }
int native_send(int n) noexcept { return n; }
using Provider = fx::use_policy<fx::bound<PublishInt, static_cast<PublishInt>(&outbound::publish), NoEffects>,
                                fx::bound<decltype(&native_send), &native_send, NoEffects>>;
'''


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
    for symbol in ('outbound::publish(int)', prefix + 'native_send'):
        assert f'caller.o: verified effect bound "{symbol}" has no matching guarantee in provider.o' in plain.stderr, plain
    assert 'publish(double)' not in plain.stderr and '_ZN8outbound7publishEi' not in plain.stderr, plain

    traced = invoke(*inputs, '--trace-engine=json')
    assert traced.returncode == 1 and not traced.stdout, traced
    events = [json.loads(line) for line in traced.stderr.splitlines()]
    [link] = [event for event in events if event.get('kind') == 'Link' and event.get('error_here')]
    assert link['errors'] == plain.stderr, (link, plain)

    terminal = Tui(ycxx, scope, env, size=(42, 280), command=[*options, *inputs, '--trace-engine=interactive'])

    def names_function_in_color(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return any('\x1b[1;31m' in row and 'outbound::publish(int)' in row for row in pane)

    try:
        assert terminal.read_until(lambda output: b'the build has ended' in output, timeout=15)
        terminal.send(b'x')
        assert terminal.read_until(names_function_in_color, timeout=15), plain_lines(terminal.last_frame())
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
    assert f'mangled.o: verified effect bound "{fallback.decode()}" requires one strong definition' in failed.stderr, failed


def main():
    ycxx = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='ycxx-policy-link-') as directory:
        scope = Path(directory).resolve()
        (scope / 'policy.hpp').write_text(DECLARATIONS)
        (scope / 'caller.cpp').write_text(CALLER)
        (scope / 'provider.cpp').write_text(PROVIDER)
        check_link(ycxx, scope, 'x86_64-linux-gnu', ['-nostdlib'], '')
        check_link(ycxx, scope, 'arm64-apple-darwin', [], '_')


if __name__ == '__main__':
    main()
