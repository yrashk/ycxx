"""C23 ISO dialect and repeated Linux assert.h inclusion, cold and resident (#4707–9)."""

import os
from pathlib import Path
import re
import resource
import shutil
import signal
import subprocess
import sys

from process import Env, failures


FIXTURES = Path(__file__).resolve().parents[1] / 'own/c23'
PROFILES = ('spec', 'gcc', 'clang')


def check_marker(world, flags, freestanding):
    # N3096 §§6.10 and 7.1.3. Both environments select the ISO path unless
    # the user explicitly removes the implementation's dialect marker.
    options = [*flags, '-ffreestanding'] if freestanding else flags
    strict = b'int strict_dialect = 1;'
    extended = b'int extended_dialect = 0;'
    for undefine in (False, True, False):
        overrides = ['-U__STRICT_ANSI__'] if undefine else []
        args = [*options, *overrides, '-E', 'dialect.pp.c']
        cold = world.cxx(args, world.scope, world.cold)
        resident = world.cxx(args, world.scope, world.daemon)
        assert cold == resident, (args, cold, resident)
        status, output, diagnostics = cold
        assert status == 0 and not diagnostics, (args, cold)
        lines = [line for line in output.splitlines() if line and not line.startswith(b'#')]
        assert lines == [extended if undefine else strict], (args, output)


def disable_core():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def check_assert(world, flags, line):
    # N3096 §7.2. Each run checks enabled, disabled and restored assertions
    # using a side effect before reaching the independent failing assertion.
    program = world.scope / 'repeat'
    options = [*flags, '-pedantic-errors', '-D_POSIX_C_SOURCE=200809L']
    for trigger in (False, True, False):
        overrides = ['-DTRIGGER_FAILURE=1'] if trigger else []
        args = [*options, *overrides, 'repeat.run.c', '-o', program.name]
        for env in (world.cold, world.daemon):
            program.unlink(missing_ok=True)
            outcome = world.cxx(args, world.scope, env)
            assert outcome == (0, b'', b''), (args, outcome)
            if env is world.cold:
                reference = program.read_bytes()
            else:
                assert program.read_bytes() == reference, args
        # Both builds produced the same bytes. Execute the resident image once.
        run = subprocess.run([program], cwd=world.scope, env=dict(world.base, LC_ALL='C'),
                             capture_output=True, timeout=15, preexec_fn=disable_core)
        if not trigger:
            assert (run.returncode, run.stdout, run.stderr) == (0, b'', b''), (args, run)
            continue
        assert run.returncode == -signal.SIGABRT and not run.stdout, (args, run)
        assert f'checks.h:{line}:'.encode() in run.stderr, (args, run.stderr)
        assert re.search(rb"\bverify\b.*Assertion [`']!i' failed", run.stderr), (args, run.stderr)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for name in ('dialect.pp.c', 'dialect.h'):
            shutil.copyfile(FIXTURES / 'preprocessor/strict-marker' / name, world.scope / name)
        for name in ('repeat.run.c', 'checks.h'):
            shutil.copyfile(FIXTURES / 'expressions/hosted-assert' / name, world.scope / name)
        [line] = [n for n, text in enumerate((world.scope / 'checks.h').read_text().splitlines(), 1)
                  if 'assert(!i);' in text]
        pid = None
        for profile in PROFILES:
            flags = ['-x', 'c', '-std=c23', f'-fcompat={profile}']
            check_marker(world, flags, freestanding=False)
            if pid is None:
                pid = world.pid()
            check_marker(world, flags, freestanding=True)
            check_assert(world, flags, line)
            world.same_daemon(f'C23 hosted assert in {profile}', pid)
    finally:
        world.close()
    sys.exit(bool(failures))
