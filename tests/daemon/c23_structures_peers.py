"""Run pinned peer and cross-compiler checks for #4401 on x86-64 Linux.

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_peers.py build/bin/ycxx

Require 32 peer workloads, four additional wide mixed controls and 96 ABI
runs. The ABI runs use both directions and both header variants, with the
consumer's linker. Pass --peers-only for just the 36 independent controls.
"""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from c23_procedural_peers import PEERS, command, digest, peer_driver, version, warmup
from c23_structures import ERRORS, PROFILES, PROGRAMS, TARGET, flags, prepare, variant
from process import Env, failures


def measure(world, work, row):
    name, peer = row['name'], row['peer']
    row['inputs'] = prepare(work, name)
    if row['wide']:
        header = work / 'mixed/library.h'
        header.write_text(variant(header.read_text(), True, True))
        row['inputs']['mixed/library.h'] = digest(header)
    if row['kind'] == 'abi':
        row['versions']['ycxx'] = version(world.ycxx)
    for source in PROGRAMS[name]:
        cpp = source.endswith('.cpp')
        ycxx = row['consumer' if cpp else 'provider'] == 'ycxx'
        obj = Path(source).stem + '.o'
        if ycxx:
            args = flags(row['profile'])
        else:
            args = [peer_driver(peer, cpp, row), row['opt'], '-std=c++26' if cpp else '-std=c23',
                    '-pedantic-errors', '-nostdinc', '-fno-lto']
            if peer == 'clang':
                args.append('-fno-addrsig')  # Unsupported ELF metadata (#489).
        command(world, work, row, source, [*args, '-c', source, '-o', obj], ycxx=ycxx)
        row['objects'][obj] = digest(work / obj)
    ycxx_link = row['consumer'] == 'ycxx'
    link = ([*flags(row['profile']), '-nostdlib'] if ycxx_link
            else [peer_driver(peer, name == 'mixed', row), '-no-pie'])
    command(world, work, row, 'link', [*link, *row['objects'], '-o', 'program'], ycxx=ycxx_link)
    row['sha256'] = digest(work / 'program')
    command(world, work, row, 'run', ['./program'])


def cases(peer, peers_only):
    for name in PROGRAMS:
        yield 'peer', name, False, peer, peer, '', 'peer'
    yield 'wide', 'mixed', True, peer, peer, '', 'peer'
    if not peers_only:
        for wide in (False, True):
            for profile in PROFILES:
                for provider, consumer in ((peer, 'ycxx'), ('ycxx', peer)):
                    for mode in ('cold', 'resident'):
                        yield 'abi', 'mixed', wide, provider, consumer, profile, mode


def matrix(world, scope, peers_only):
    passed = dict(peer=0, wide=0, abi=0)
    pid = None
    if world:
        try:
            pid = warmup(world)
        except ERRORS as error:
            reason = str(error)
    for peer in PEERS:
        for opt in ('-O0', '-O2'):
            for kind, name, wide, provider, consumer, profile, mode in cases(peer, peers_only):
                row = dict(kind=kind, name=name, wide=wide, target=TARGET, peer=peer, opt=opt,
                           provider=provider, consumer=consumer, profile=profile, mode=mode,
                           versions={}, objects={}, stage='setup', status={}, diagnostics={}, passed=False)
                if mode == 'cold':
                    reference = None
                try:
                    if kind == 'abi' and world is None:
                        raise ValueError('missing YCXX driver')
                    if mode == 'resident' and not pid:
                        raise ValueError(reason)
                    with tempfile.TemporaryDirectory(dir=scope) as work:
                        measure(world, Path(work), row)
                    result = row['inputs'], row['objects'], row['sha256']
                    if mode == 'cold':
                        reference = result
                    elif mode == 'resident':
                        row['pid'] = world.pid()
                        if row['pid'] != pid:
                            raise ValueError('resident daemon changed or stopped')
                        if result != reference:
                            raise ValueError('missing or different cold inputs, objects or executable')
                    row['passed'] = True
                    passed[kind] += 1
                except (subprocess.TimeoutExpired, subprocess.CalledProcessError) as error:
                    row['error'] = str(error)
                    row['diagnostics'][row['stage']] = dict(
                        stdout=(error.stdout or b'').decode(errors='replace'),
                        stderr=(error.stderr or b'').decode(errors='replace'))
                except ERRORS as error:
                    row['error'] = str(error)
                print(json.dumps(row), flush=True)
    if pid:
        world.same_daemon('C structures peer matrix', pid)
    return passed == dict(peer=32, wide=4, abi=0 if peers_only else 96) and not failures


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--peers-only', action='store_true')
    group.add_argument('ycxx', nargs='?', type=Path)
    args = parser.parse_args()
    if args.ycxx and args.ycxx.is_file():
        world = Env(str(args.ycxx.resolve()))
        try:
            success = matrix(world, world.scope, False)
        finally:
            world.close()
    else:
        with tempfile.TemporaryDirectory() as root:
            success = matrix(None, root, args.peers_only)
    sys.exit(int(not success or bool(failures)))
