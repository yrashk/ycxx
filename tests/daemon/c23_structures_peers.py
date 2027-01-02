"""Run pinned peer and cross-compiler checks for #4401, #4857 and #4901 on native hosts.

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_peers.py build/bin/ycxx

Require 32 peer workloads, four additional wide mixed controls and 96 ABI
runs. The ABI runs use both directions and both header variants, with the
consumer's linker. Pass --peers-only for just the 36 independent controls.
Use --record-abi to run a separate set of 48 peer controls and 576 ABI runs.
Use --callback-abi for 16 peer controls and 192 callback ABI runs.
Use --short-enum-abi for 4 peer controls and 48 signed short enum ABI runs (#5019).
Use --stack-abi for 32 peer controls and 192 ABI runs after eight or nine ints.
"""

import argparse
from hashlib import sha256
import json
import os
import platform
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from c23_procedural_peers import PEERS, command, digest, peer_driver, version, warmup
from c23_structures import CORPUS, ERRORS, PROFILES, PROGRAMS, TARGET, flags, prepare, variant
from process import Env, failures


# N3096 §§6.5.2.2–3, 6.7.2.1, 6.7.6.3 and AMD64 psABI §3.2.3.
# Each C provider has one C++ observer. Preserve the original headers.
RECORDS = {
    'value_bit_fields': ('values.run.c', 'values.h'),
    'array_transport': ('transport.run.c', 'provider.h'),
    'pointer_transport': ('transport.run.c', 'provider.h'),
    'nested_transport': ('transport.run.c', 'provider.h'),
    'union_transport': ('transport.run.c', 'provider.h'),
    'union_bit_fields': ('union.run.c', 'access.h'),
    'bool_bit_fields': ('bool.run.c', 'access.h'),
    'record_factory_callback': ('factory.run.c', 'factory.h'),
    'record_call_init': ('read.run.c', 'read.h'),
    'record_call_assign': ('assign.run.c', 'assign.h'),
    'record_call_arg': ('dispatch.run.c', 'dispatch.h'),
    'record_call_return': ('forward.run.c', 'forward.h'),
}
CALLBACKS = {
    name: ('mixed.run.c', 'provider.h', 'checks.h')
    for name in ('callback-storage', 'linked-callbacks', 'callback-parameter-bounds')
}
CALLBACKS['wide-record-callbacks'] = ('dispatch.run.c', 'dispatch.h', 'caller.h', 'handlers.h')
SHORT_ENUMS = {'short_enum_exchange': ('provider.run.c',)}
NATIVE = RECORDS | CALLBACKS | SHORT_ENUMS

# Apple arm64 stack argument rules and AAPCS64 §6.8 (#4999). Each prefix
# runs in its own executable so a disagreement cannot hide the next one.
STACK = {
    f'after{count}-{lang}': (f'provider.{lang}', f'caller{count}.{other}', 'provider.h', f'caller{count}.h')
    for count in (8, 9) for lang, other in (('c', 'cpp'), ('cpp', 'c'))
}


def record_target():
    targets = {('linux', 'x86_64'): TARGET,
               ('linux', 'aarch64'): 'aarch64-unknown-linux-gnu',
               ('darwin', 'arm64'): 'arm64-apple-darwin'}
    return targets[sys.platform, platform.machine()]


def build(world, work, row):
    name = row['name']
    darwin = row['target'] == 'arm64-apple-darwin'
    if name in NATIVE or name in STACK:
        # PARITY: by design: the provisioned Darwin oracle and Linux packages
        # use different patch releases. Preserve the measured version per row.
        versions = ('23.1.5', '23.1.8') if darwin else ('23.1.6', '23.1.8', '23.1.9')
        native = [f"--target={row['target']}", '-nostdinc', '-fcompat=' + row['profile']]
        if name in STACK:
            root = Path(__file__).with_name('c23_packed')
            provider, caller, *headers = STACK[name]
            sources = provider, caller
        else:
            root = CORPUS.parent / 'expressions' / name
            provider, *headers = NATIVE[name]
            sources = provider, 'observer.cpp'
        row['inputs'] = {}
        for source in (*sources, *headers, 'api.h'):
            shutil.copyfile(root / source, work / source)
            row['inputs'][source] = digest(work / source)
    else:
        versions = ('23.1.6',)
        native = flags(row['profile'])
        sources = PROGRAMS[name]
        row['inputs'] = prepare(work, name)
    if row['wide']:
        header = work / 'mixed/library.h'
        header.write_text(variant(header.read_text(), True, True))
        row['inputs']['mixed/library.h'] = digest(header)
    if row['kind'] == 'abi':
        row['versions']['ycxx'] = version(world.ycxx)
    for source in sources:
        cpp = source.endswith('.cpp')
        consumer = source == sources[1] if name in STACK else cpp
        driver = row['consumer' if consumer else 'provider']
        ycxx = driver == 'ycxx'
        obj = Path(source).stem + '.o'
        if ycxx:
            args = native
        else:
            args = [peer_driver(driver, cpp, row, clang_versions=versions), row['opt'], '-std=c++26' if cpp else '-std=c23',
                    '-pedantic-errors', '-nostdinc', '-fno-lto']
            if driver == 'clang' and not darwin:
                args.append('-fno-addrsig')  # Unsupported ELF metadata (#489).
        command(world, work, row, source, [*args, '-c', source, '-o', obj], ycxx=ycxx)
        row['objects'][obj] = digest(work / obj)
    ycxx_link = row['consumer'] == 'ycxx'
    # PARITY: by design: Mach-O uses the hosted driver and no ELF linker flags.
    if ycxx_link:
        link = native if darwin else [*native, '-nostdlib']
    else:
        cpp = sources[1].endswith('.cpp') if name in STACK else any(source.endswith('.cpp') for source in sources)
        link = [peer_driver(row['consumer'], cpp, row, clang_versions=versions)]
        if not darwin:
            link.append('-no-pie')
    command(world, work, row, 'link', [*link, *row['objects'], '-o', 'program'], ycxx=ycxx_link)
    row['sha256'] = digest(work / 'program')


# SHA-256 of the sorted JSON input digest map for each observed fixture.
# Changes to any translation unit or header require fresh native evidence.
DARWIN_STACK_INPUTS = {
    'after8-c': '5ecf1e0e060b1a0d7e6c776073fb2d2ba86c77d7e7645fdde7613bf10a4bfbcb',
    'after8-cpp': 'f24aa4f3164157743473972fbbbd8c4fbb237ecb43921f22466173dd963e70e1',
    'after9-c': 'ed2da812c39e8cf34757dd9e965a1ee999013473721456b962e1ca190817caba',
    'after9-cpp': 'd0eb3c9f4816950911b87044dd7ba05aae952f548feb7a86854f8d78e7255c16',
}


def expected_stack_status(row):
    # #4999, #5033. Darwin artifacts 18449605900 and 18454970529.
    # Require full success against the selected convention. A mismatch
    # is expected only across conventions, with pinned native peers.
    if row['name'] not in STACK or row['target'] != 'arm64-apple-darwin':
        return None
    endpoints = {row['provider'], row['consumer']}
    if 'ycxx' in endpoints:
        # Require a fresh native measurement of the GCC profile
        # against both peers before recording any new expectation.
        if row['profile'] == 'gcc' or endpoints != {'ycxx', 'gcc'}:
            return None
    elif endpoints != {'gcc', 'clang'}:
        return None
    banners = row['versions'].values()
    if 'gcc' in endpoints and not any(v in ('gcc-16 (Homebrew GCC 16.2.0) 16.2.0',
                                            'g++-16 (Homebrew GCC 16.2.0) 16.2.0') for v in banners):
        return None
    if 'clang' in endpoints and not any(v.split()[:3] == ['clang', 'version', '23.1.5'] for v in banners):
        return None
    if sha256(json.dumps(row['inputs'], sort_keys=True).encode()).hexdigest() != DARWIN_STACK_INPUTS[row['name']]:
        raise ValueError('changed stack fixture requires new Darwin measurements (#5033)')
    return 62


def run(world, work, row):
    try:
        command(world, work, row, 'run', ['./program'])
    finally:
        # A stack mismatch remains a failed run. Preserve every field the
        # provider could check, without decoding a signal or a timeout.
        status = row['status'].get('run')
        if row['name'] in STACK and status is not None and 'run' not in row['diagnostics']:
            fields = ('first.a[0]', 'between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end')
            if 0 <= status < 1 << len(fields):
                row['stack_mismatches'] = [field for bit, field in enumerate(fields) if status & (1 << bit)]
            elif 129 <= status <= (136 if row['name'].startswith('after8-') else 137):
                row['stack_mismatches'] = [f'p{status - 128}']


def cases(peer, peers_only, records=False, callbacks=False, short_enums=False, stack=False):
    fixtures = STACK if stack else SHORT_ENUMS if short_enums else CALLBACKS if callbacks else RECORDS if records else PROGRAMS
    for name in fixtures:
        yield 'peer', name, False, peer, peer, '', 'peer'
        if stack:
            other = 'clang' if peer == 'gcc' else 'gcc'
            yield 'peer', name, False, peer, other, '', 'peer'
    if fixtures is PROGRAMS:
        yield 'wide', 'mixed', True, peer, peer, '', 'peer'
    if not peers_only:
        variants = ([('mixed', False), ('mixed', True)] if fixtures is PROGRAMS
                    else [(name, False) for name in fixtures])
        for name, wide in variants:
            for profile in PROFILES:
                for provider, consumer in ((peer, 'ycxx'), ('ycxx', peer)):
                    for mode in ('cold', 'resident'):
                        yield 'abi', name, wide, provider, consumer, profile, mode


def matrix(world, scope, peers_only, records=False, callbacks=False, short_enums=False, stack=False):
    native = records or callbacks or short_enums or stack
    target = record_target() if native else TARGET
    compiler = digest(Path(world.ycxx)) if native and world else None
    verified = dict(peer=0, wide=0, abi=0)
    seen = set()
    unique = True
    pid = None
    if world:
        try:
            pid = warmup(world, target)
        except ERRORS as error:
            reason = str(error)
    for peer in PEERS:
        for opt in ('-O0', '-O2'):
            workloads = cases(peer, peers_only, records, callbacks, short_enums, stack)
            for kind, name, wide, provider, consumer, profile, mode in workloads:
                row = dict(kind=kind, name=name, wide=wide, target=target, peer=peer, opt=opt,
                           provider=provider, consumer=consumer, profile=profile, mode=mode,
                           versions={}, objects={}, stage='setup', status={}, diagnostics={}, passed=False)
                if native:
                    row['commands'] = {}
                    row['revision'] = os.environ.get('GITHUB_SHA')
                    if kind == 'abi':
                        row['compiler_sha256'] = compiler
                if mode == 'cold':
                    reference = None
                try:
                    key = peer, opt, kind, name, wide, provider, consumer, profile, mode
                    if key in seen:
                        unique = False
                        raise ValueError('duplicate matrix case')
                    seen.add(key)
                    if kind == 'abi' and world is None:
                        raise ValueError('missing YCXX driver')
                    if mode == 'resident' and not pid:
                        raise ValueError(reason)
                    with tempfile.TemporaryDirectory(dir=scope) as work:
                        build(world, Path(work), row)
                        # Even on ABI disagreement, check the resident process and
                        # compare every input and binary before the runtime verdict.
                        result = row['inputs'], row['objects'], row['sha256']
                        if mode == 'cold':
                            reference = result
                        elif mode == 'resident':
                            row['pid'] = world.pid()
                            if row['pid'] != pid:
                                raise ValueError('resident daemon changed or stopped')
                            if result != reference:
                                raise ValueError('missing or different cold inputs, objects or executable')
                        expected = expected_stack_status(row)
                        if expected is not None:
                            row['expected_stack_status'] = expected
                        try:
                            run(world, Path(work), row)
                        except ValueError:
                            if (expected is None or row['status'].get('run') != expected
                                    or row.get('stack_mismatches') != ['between', 'last.a[0]', 'last.a[1]',
                                                                       'last.a[2]', 'end']):
                                raise
                            row['error'] = 'known Darwin GCC stack disagreement (#5033)'
                        else:
                            row['passed'] = True
                            if expected is not None:
                                raise ValueError('unexpected Darwin GCC stack agreement, review #5033')
                    verified[kind] += 1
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
    if not unique:
        return False
    if native:
        controls, mixed = (32, 192) if stack else (4, 48) if short_enums else (16, 192) if callbacks else (48, 576)
        abi = 0 if peers_only else mixed
        return (len(seen) == controls + abi
                and verified == dict(peer=controls, wide=0, abi=abi)
                and (not world or compiler == digest(Path(world.ycxx))) and not failures)
    return verified == dict(peer=32, wide=4, abi=0 if peers_only else 96) and not failures


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    suite = parser.add_mutually_exclusive_group()
    suite.add_argument('--record-abi', action='store_true')
    suite.add_argument('--callback-abi', action='store_true')
    suite.add_argument('--short-enum-abi', action='store_true')
    suite.add_argument('--stack-abi', action='store_true')
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--peers-only', action='store_true')
    group.add_argument('ycxx', nargs='?', type=Path)
    args = parser.parse_args()
    selected = args.record_abi, args.callback_abi, args.short_enum_abi, args.stack_abi
    if any(selected):
        sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
        from tests.driver.toolchain import load_toolchains_env
        load_toolchains_env()
    if args.ycxx and args.ycxx.is_file():
        world = Env(str(args.ycxx.resolve()))
        try:
            success = matrix(world, world.scope, False, *selected)
        finally:
            world.close()
    else:
        with tempfile.TemporaryDirectory() as root:
            success = matrix(None, root, args.peers_only, *selected)
    sys.exit(int(not success or bool(failures)))
