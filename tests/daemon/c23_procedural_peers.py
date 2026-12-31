"""Run the x86-64 Linux procedural C peer and mixed ABI checks (#4082).

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural_peers.py build/bin/ycxx

Emit one JSON line per execution, including failed attempts. Require 44
peer-only and 48 cross-compiler runs, using the C++ consumer's linker.
"""

from functools import cache
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile

from c23_procedural import CORPUS, PROGRAMS, TARGET
from process import Env, failures


PEERS = {
    'gcc': (('YCXX_GCC', 'gcc-16'), ('YCXX_GXX', 'g++-16')),
    'clang': (('YCXX_CLANG', 'clang-23'), ('YCXX_CLANGXX', 'clang++-23')),
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


@cache
def version(exe):
    result = subprocess.run([exe, '--version'], capture_output=True, timeout=15, check=True)
    return (result.stdout or result.stderr).decode(errors='replace').partition('\n')[0]


@cache
def gcc_version(exe):
    result = subprocess.run([exe, '-dumpfullversion'], capture_output=True, timeout=15, check=True)
    return result.stdout.decode(errors='replace').strip()


def peer_driver(peer, cpp, row, *, clang_versions=('23.1.6',)):
    variable, default = PEERS[peer][cpp]
    name = os.environ.get(variable) or default
    exe = shutil.which(name)
    if not exe:
        raise ValueError(f'{variable}={name} is not executable')
    banner = version(exe)
    row['versions']['c++' if cpp else 'c'] = banner
    pinned = '|'.join(map(re.escape, clang_versions))
    pattern = rf'clang version (?:{pinned})\b' if peer == 'clang' else r'(gcc|g\+\+).*\b16\.2\.0\b'
    if not re.search(pattern, banner, re.IGNORECASE):
        raise ValueError(f'expected {default}, got {banner}')
    if peer == 'gcc' and (full := gcc_version(exe)) != '16.2.0':
        raise ValueError(f'{exe} -dumpfullversion reported {full!r}, expected 16.2.0')
    return os.path.abspath(exe)


def command(world, work, row, stage, args, *, ycxx=False):
    row['stage'] = stage
    row['command'] = args
    if 'commands' in row:
        if ycxx:
            driver = world.ycxx if row['mode'] == 'cold' else world.driver
            row['commands'][stage] = [driver, 'cxx', *args]
        else:
            row['commands'][stage] = args
    if ycxx:
        env = world.cold if row['mode'] == 'cold' else world.daemon
        rc, out, err = world.cxx(args, work, env, timeout=60)
    else:
        result = subprocess.run(args, cwd=work, capture_output=True, timeout=5 if stage == 'run' else 60)
        rc, out, err = result.returncode, result.stdout, result.stderr
    row['status'][stage] = rc
    if out or err:
        row['diagnostics'][stage] = dict(stdout=out.decode(errors='replace'), stderr=err.decode(errors='replace'))
    if rc or (stage == 'run' and (out or err)):
        raise ValueError(f'{stage} failed')
    del row['command']


def measure(world, work, row):
    name, peer = row['name'], row['peer']
    mixed = name == 'mixed'
    sources = PROGRAMS[name]
    work.mkdir()
    for source in sources + (['mixed/range.h'] if mixed else []):
        path = work / source
        path.parent.mkdir(exist_ok=True)
        shutil.copyfile(CORPUS / source, path)
        row['inputs'][source] = digest(path)

    # By design: these executables run directly on the AMD64 Linux host.
    if sys.platform != 'linux' or platform.machine() != 'x86_64':
        raise ValueError('requires x86-64 Linux')
    if row['kind'] == 'abi':
        row['versions']['ycxx'] = version(world.ycxx)
    native = [f'--target={TARGET}', '-nostdinc', '-fcompat=' + row['profile']]
    for source in sources:
        cpp = source.endswith('.cpp')
        ycxx = row['consumer' if cpp else 'provider'] == 'ycxx'
        obj = Path(source).stem + '.o'
        if ycxx:
            args = native
        else:
            args = [peer_driver(peer, cpp, row), row['opt'], '-std=c++26' if cpp else '-std=c23',
                    '-pedantic-errors', '-nostdinc', '-fno-lto']
            if peer == 'clang':
                args.append('-fno-addrsig')  # The native ELF reader excludes this metadata (#489).
        command(world, work, row, source, [*args, '-c', source, '-o', obj], ycxx=ycxx)
        row['objects'][obj] = digest(work / obj)

    ycxx_link = row['consumer'] == 'ycxx'
    link = [*native, '-nostdlib'] if ycxx_link else [peer_driver(peer, mixed, row), '-no-pie']
    command(world, work, row, 'link', [*link, *row['objects'], '-o', 'program'], ycxx=ycxx_link)
    row['sha256'] = digest(work / 'program')
    command(world, work, row, 'run', ['./program'])


def cases(peer):
    for name in PROGRAMS:
        yield 'peer', name, peer, peer, '', 'peer'
    for profile in ('spec', 'gcc', 'clang'):
        for provider, consumer in ((peer, 'ycxx'), ('ycxx', peer)):
            for mode in ('cold', 'resident'):
                yield 'abi', 'mixed', provider, consumer, profile, mode


def warmup(world, target=TARGET):
    source = world.scope / 'warmup.c'
    source.write_text('int main(void) { return 0; }\n')
    args = [f'--target={target}', '-nostdinc', '-fsyntax-only', source.name]
    rc, out, err = world.cxx(args, world.scope, world.daemon, timeout=60)
    if rc:
        raise ValueError(f'daemon warmup failed ({rc}): {out!r} {err!r}')
    pid = world.pid()
    if not pid:
        raise ValueError('daemon unavailable after warmup')
    return pid


def matrix(world, scope):
    passed = dict(peer=0, abi=0)
    pid = None
    if world is not None:
        try:
            pid = warmup(world)
        except (OSError, subprocess.SubprocessError, ValueError) as error:
            warmup_error = str(error)
    for peer in PEERS:
        for opt in ('-O0', '-O2'):
            for kind, name, provider, consumer, profile, mode in cases(peer):
                row = dict(kind=kind, name=name, target=TARGET, peer=peer, opt=opt, provider=provider,
                           consumer=consumer, profile=profile, mode=mode, versions={}, inputs={}, objects={},
                           stage='setup', status={}, diagnostics={}, passed=False)
                work = scope / f'{peer}{opt}-{name}-{provider}-{profile}-{mode}'
                if mode == 'cold':
                    reference = None
                try:
                    if kind == 'abi' and world is None:
                        raise ValueError('missing or non-executable YCXX driver')
                    if mode == 'resident' and pid is None:
                        raise ValueError(warmup_error)
                    measure(world, work, row)
                    if mode == 'cold':
                        reference = row['objects'], row['sha256']
                    elif mode == 'resident':
                        row['pid'] = world.pid()
                        if row['pid'] != pid:
                            raise ValueError('resident daemon changed or stopped')
                        if reference != (row['objects'], row['sha256']):
                            raise ValueError('missing or different cold objects or executable')
                    row['passed'] = True
                    passed[kind] += 1
                except (subprocess.TimeoutExpired, subprocess.CalledProcessError) as error:
                    row['error'] = str(error)
                    row['diagnostics'][row['stage']] = dict(
                        stdout=(error.stdout or b'').decode(errors='replace'),
                        stderr=(error.stderr or b'').decode(errors='replace'))
                except (OSError, ValueError) as error:
                    row['error'] = str(error)
                print(json.dumps(row), flush=True)
    if pid is not None:
        world.same_daemon('procedural C peer matrix', pid)
    return passed == dict(peer=44, abi=48)


if __name__ == '__main__':
    driver = Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else None
    if driver and driver.is_file() and os.access(driver, os.X_OK):
        world = Env(str(driver))
        try:
            success = matrix(world, world.scope)
        finally:
            world.close()
    else:
        # Preserve the peer-only controls even when YCXX cannot run.
        with tempfile.TemporaryDirectory() as work:
            success = matrix(None, Path(work))
    sys.exit(int(not success or bool(failures)))
