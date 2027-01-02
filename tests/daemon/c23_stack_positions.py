"""Observe native Darwin arm64 caller and callee placement with independent peers (#5033)."""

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
        for peer, cpp, opt in product(('gcc', 'clang'), (False, True), ('-O0', '-O2')):
            standard = 'c++26' if cpp else 'c23'
            row = dict(target='arm64-apple-darwin', revision=os.environ.get('GITHUB_SHA'),
                       inputs=inputs, host=host, peer=peer, standard=standard, opt=opt,
                       commands=[], status=[], versions={}, objects={}, passed=False)
            try:
                driver = peer_driver(peer, cpp, row, clang_versions=CLANG)
                for stem in ('sender', 'receiver'):
                    obj = stem + '.o'
                    invoke(work, row, driver, opt, '-x', 'c++' if cpp else 'c', '-std=' + standard,
                           '-pedantic-errors', '-nostdinc', '-fno-lto', '-c', str(ROOT / (stem + '.c')), '-o', obj)
                    row['objects'][obj] = digest(work / obj)
                invoke(work, row, driver, 'sender.o', 'receiver.o', 'observer.o', 'report.o', '-o', 'probe')
                row['sha256'] = digest(work / 'probe')
                invoke(work, row, './probe')
                row['passed'] = True
                passed += 1
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                row['error'] = str(error)
            print(json.dumps(row), flush=True)
        return passed == 8


if __name__ == '__main__':
    sys.exit(int(not matrix()))
