"""Observe native Darwin arm64 caller and callee placement with independent peers (#5033)."""

from collections import Counter
from itertools import product
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
from tempfile import TemporaryDirectory

from c23_procedural_peers import digest, peer_driver


ROOT = Path(__file__).with_suffix('')
SOURCES = ('probe.h', 'sender.c', 'receiver.c', 'observer.s', 'report.c')
CLANG = ('23.1.5', '23.1.8')


def invoke(cwd, row, *args):
    row['commands'].append(args)
    result = subprocess.run(args, cwd=cwd, timeout=30, capture_output=True, text=True)
    if result.stderr:
        row.setdefault('diagnostics', []).append(result.stderr)
    row['status'].append(result.returncode)
    if args[0] == './probe':
        row['observations'] = result.stdout.splitlines()
    result.check_returncode()


def positions(lines):
    """Require reciprocal evidence for every field within the measured windows."""
    expected = []
    result = {}
    last = ['last.a[0]', 'last.a[1]', 'last.a[2]', 'end']
    original = ['first.a[0]', 'between', *last]
    for n, limit, fields in (('8', 24, original), ('9', 28, [*original, 'p9']),
                             ('last9', 20, [*last, 'p9']), ('last7', 8, last),
                             ('pair8', 12, ['first.a[0]', 'second.a[0]', 'end'])):
        offsets = {}
        for field in fields:
            key = f'{n} callee {field} SP+'
            values = [int(line[len(key):]) for line in lines if line.startswith(key)]
            if len(values) != 1 or values[0] not in range(0, 56, 4) or values[0] in offsets.values():
                raise ValueError(f'missing or invalid placement for {n} {field}')
            offset = offsets[field] = values[0]
            expected.append(key + str(offset))
            expected.append(f'{n} caller extended {field} SP+{offset}')
            expected.append(f'{n} caller exact {field} SP+{offset}' if offset < limit
                            else f'{n} {field} no exact caller observation')
        result[n] = offsets
    if Counter(lines) != Counter(expected):
        raise ValueError('incomplete or inconsistent caller observations')
    return result


def matrix():
    if (sys.platform, platform.machine()) != ('darwin', 'arm64'):
        raise RuntimeError('requires native Darwin arm64')
    inputs = {name: digest(ROOT / name) for name in SOURCES}
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        # The assembly boundary and reporting code are identical for all eight lanes.
        host = dict(commands=[], status=[], versions={})
        clang = peer_driver('clang', False, host, clang_versions=CLANG)
        invoke(work, host, clang, '-c', str(ROOT / 'observer.s'), '-o', 'observer.o')
        invoke(work, host, clang, '-std=c23', '-fno-lto', '-c', str(ROOT / 'report.c'), '-o', 'report.o')
        host['objects'] = {name: digest(work / name) for name in ('observer.o', 'report.o')}
        passed = 0
        reference = {}
        for peer, cpp, opt in product(('gcc', 'clang'), (False, True), ('-O0', '-O2')):
            standard = 'c++26' if cpp else 'c23'
            row = dict(target='arm64-apple-darwin', revision=os.environ.get('GITHUB_SHA'),
                       inputs=inputs, host=host, peer=peer, standard=standard, opt=opt,
                       commands=[], status=[], versions={}, objects={}, passed=False)
            try:
                lane = work / (peer + '-' + standard + opt)
                lane.mkdir()
                driver = peer_driver(peer, cpp, row, clang_versions=CLANG)
                for stem in ('sender', 'receiver'):
                    obj = stem + '.o'
                    invoke(lane, row, driver, opt, '-x', 'c++' if cpp else 'c', '-std=' + standard,
                           '-pedantic-errors', '-nostdinc', '-fno-lto', '-c', str(ROOT / (stem + '.c')), '-o', obj)
                    row['objects'][obj] = digest(lane / obj)
                invoke(lane, row, driver, 'sender.o', 'receiver.o', str(work / 'observer.o'), str(work / 'report.o'), '-o', 'probe')
                row['sha256'] = digest(lane / 'probe')
                invoke(lane, row, './probe')
                offsets = row['positions'] = positions(row['observations'])
                if offsets != reference.setdefault(peer, offsets):
                    raise ValueError('placement changed across languages or optimization levels')
                row['passed'] = True
                passed += 1
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                row['error'] = str(error)
            print(json.dumps(row), flush=True)
        return passed == 8


if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from tests.driver.toolchain import load_toolchains_env
    load_toolchains_env()
    sys.exit(int(not matrix()))
