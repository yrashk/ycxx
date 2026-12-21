"""Offline Linux x86-64 Miniz provider and codec gates (#4402). See docs/realworld/miniz.md."""

import argparse
import hashlib
import io
import itertools
import json
from pathlib import Path
import platform
import resource
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time

from c23_procedural_edits import edit, trace
from c23_procedural_peers import digest, peer_driver, version
from process import Env, failures


REV = '77d0dce8627735138c51770d1799a1ef48f2117d'
ARCHIVE = 'baa14349e7c5efb4a493a03af7d2f29d0ef45d87d488567fe5360edb33f8b7ba'
EXPORT = 'dd6af47d51185caca206be009c7261eb85ae8a2b97f11493d9cbafb7cdf336b9'
TARGET = 'x86_64-unknown-linux-gnu'
ROOTS = ('miniz.c', 'miniz_tdef.c', 'miniz_tinfl.c')
STOCK = (*ROOTS, 'miniz_zip.c')
CASES = ('empty', 'short', 'repetitive', 'binary')
PROFILES = ('spec', 'gcc', 'clang')
LANGS = ('c', 'cpp')
COMMON = ['-pedantic-errors', '-D_POSIX_C_SOURCE=200809L', '-I', 'src']
CODEC = [*COMMON, '-DMINIZ_NO_ARCHIVE_APIS', '-DMINIZ_NO_STDIO']
CONSUMERS = Path(__file__).resolve().parents[1] / 'realworld' / 'miniz'


def authenticated(path, expected):
    with path.open('rb') as stream:
        data = stream.read(300000)
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f'wrong SHA-256 for {path}')
    return data


def prepare(work, args):
    # Only copy fixed, regular files from the exact authenticated bytes.
    src = work / 'src'
    src.mkdir()
    data = authenticated(args.archive, ARCHIVE)
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:gz') as archive:
        for name in (*STOCK, 'miniz.h', 'miniz_common.h', 'miniz_tdef.h', 'miniz_tinfl.h', 'miniz_zip.h'):
            member = archive.getmember(f'miniz-{REV}/{name}')
            if not member.isfile():
                raise ValueError(name)
            (src / name).write_bytes(archive.extractfile(member).read())
    (src / 'miniz_export.h').write_bytes(authenticated(args.export, EXPORT))
    if not args.stock:
        shutil.copyfile(CONSUMERS / 'cases.h', work / 'cases.h')
        for lang in LANGS:
            name = 'consumer.' + lang
            (work / name).write_bytes(b'#include "edit.h"\n' + (CONSUMERS / name).read_bytes())
        (work / 'edit.h').write_text('#define MINIZ_CASE_SUCCESS 0\n')
    return {path.name: digest(path) for path in sorted(src.iterdir())}


def matrix(work, args, world):
    hashes = prepare(work, args)
    versions = {}
    if world:
        versions['ycxx'] = version(world.ycxx)
    print(json.dumps(dict(target=TARGET, revision=REV, archive=ARCHIVE, inputs=hashes, versions=versions)), flush=True)
    totals = {}

    def attempt(stage, action, **fields):
        row = dict(stage=stage, passed=False, **fields)
        start = time.monotonic()
        try:
            action(row)
            row['passed'] = True
        except (OSError, subprocess.SubprocessError, ValueError, KeyError, TypeError) as error:
            row['error'] = str(error)
        row['seconds'] = time.monotonic() - start
        row['children_maxrss_kib_so_far'] = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        print(json.dumps(row), flush=True)
        counts = totals.setdefault(stage, [0, 0])
        counts[0] += int(row['passed'])
        counts[1] += 1
        return row['passed']

    def compile_one(row, flags, output=None, lang='c', traced=False):
        if output:
            (work / output).unlink(missing_ok=True)
        if row['mode'] == 'peer':
            row['versions'] = {}
            exe = peer_driver(row['profile'], lang == 'cpp', row)
            command = [exe, row['opt'], *flags]
            row['command'] = command
            result = subprocess.run(command, cwd=work, capture_output=True, timeout=90)
            rc, out, err = result.returncode, result.stdout, result.stderr
        else:
            env = world.cold if row['mode'] == 'cold' else world.daemon
            command = ['--target=' + TARGET, '-fcompat=' + row['profile'], *flags]
            if traced:
                command.insert(0, '--trace-engine=json')
            row['command'] = command
            rc, out, err = world.cxx(command, work, env, timeout=90)
        row['exit'] = rc
        if err:
            row['diagnostic'] = err[:1200].decode(errors='replace')
        if traced:
            trace([json.loads(line) for line in err.splitlines()], rc, row)
        if rc:
            raise ValueError('build failed')
        if row['stage'] == 'stock-preprocess':
            row.update(bytes=len(out), sha256=hashlib.sha256(out).hexdigest())
            if not out.strip():
                raise ValueError('empty preprocessing output')
        if output:
            row['sha256'] = digest(work / output)

    if args.stock:
        for profile, root in itertools.product(PROFILES, STOCK):
            for stage, flags in [('preprocess', ['-E']), ('syntax', ['-fsyntax-only']), ('object', ['-c', '-o', 'stock.o'])]:
                command = ['-std=c23', *COMMON, 'src/' + root, *flags]
                attempt('stock-' + stage, lambda r: compile_one(r, command, 'stock.o' if stage == 'object' else None),
                        root=root, profile=profile, mode='cold')
    else:
        codecs(work, world, attempt, compile_one)
    if hashes != {p.name: digest(p) for p in sorted((work / 'src').iterdir())}:
        raise ValueError('Miniz input changed')
    print(json.dumps(dict(totals=totals, daemon_errors=failures)))
    return not failures and all(ok == count for ok, count in totals.values())


def execute(row, work, program, op, path, expected=0):
    if op == 'encode':
        path.unlink(missing_ok=True)
    elif not path.is_file():
        raise ValueError('producer unavailable')
    result = subprocess.run(['./' + program, op, row['case'], path.name], cwd=work,
                            timeout=10, capture_output=True)
    row['run_exit'] = result.returncode
    if result.returncode != expected or result.stdout or result.stderr:
        raise ValueError('consumer failed')
    if not 0 < path.stat().st_size <= 300000:
        raise ValueError('invalid stream size')
    row['stream'] = digest(path)


def codecs(work, world, attempt, compile_one):
    peers = [(p, 'peer', opt) for p in ('gcc', 'clang') for opt in ('-O0', '-O2')]
    native = [(p, m, '') for p in PROFILES for m in ('cold', 'resident')] if world else []
    pid = None
    programs = {}
    streams = {}
    reference = {}
    peer_names = set()
    for profile, mode, opt in peers + native:
        family = 'peer' if mode == 'peer' else 'native'
        fields = dict(profile=profile, mode=mode, opt=opt)
        if mode == 'resident' and profile == PROFILES[0]:
            def warmup(row):
                nonlocal pid
                (work / 'warmup.c').write_text('int main(void) { return 0; }\n')
                compile_one(row, ['-std=c23', '-nostdinc', '-fsyntax-only', 'warmup.c'])
                pid = row['pid'] = world.pid()
                if pid is None:
                    raise ValueError('no daemon after warmup')

            attempt('daemon-warmup', warmup, **fields)
        objects = []
        for root in ROOTS:
            obj = root + '.o'
            command = ['-std=c23', *CODEC, '-c', 'src/' + root, '-o', obj]
            if attempt(family + '-object', lambda r: compile_one(r, command, obj), root=root, **fields):
                objects.append(obj)
        for lang in LANGS:
            name = '-'.join(filter(None, (profile, mode, opt, lang)))
            if mode == 'peer':
                peer_names.add(name)
            fields.update(lang=lang)
            std = '-std=c23' if lang == 'c' else '-std=c++26'
            flags = [std, *CODEC, 'consumer.' + lang, *objects, '-o', name]

            def build(row):
                if len(objects) != len(ROOTS):
                    raise ValueError('missing provider objects')
                compile_one(row, flags, name, lang)
                key = profile, lang
                if mode == 'cold':
                    reference[key] = row['sha256']
                if mode == 'resident' and row['sha256'] != reference.get(key):
                    raise ValueError('no matching cold executable')

            ready = attempt(family + '-consumer', build, **fields)
            programs[name] = ready
            for case in CASES:
                path = work / (name + '.' + case)

                def encode(row):
                    if not ready:
                        raise ValueError('consumer unavailable')
                    execute(row, work, name, 'encode', path)

                if attempt(family + '-encode', encode, case=case, **fields):
                    streams[name, case] = path
            if mode == 'resident':
                def rebuild(row):
                    if not ready:
                        raise ValueError('consumer unavailable')
                    expected = row['expected']
                    edit(work / 'edit.h', f'#define MINIZ_CASE_SUCCESS {expected}\n')
                    compile_one(row, flags, name, lang, traced=True)
                    execute(row, work, name, 'encode', work / 'edited', expected)
                    if not expected and row['sha256'] != reference[profile, lang]:
                        raise ValueError('restored image differs')

                attempt('edit', rebuild, expected=43, case='short', **fields)
                programs[name] = attempt('restore', rebuild, expected=0, case='short', **fields)

    if world:
        def measure_daemon(row):
            row['pid'] = pid
            if pid is None or world.pid() != pid:
                raise ValueError('daemon unavailable or changed during codec builds')
            status = Path(f'/proc/{pid}/status').read_text().splitlines()
            values, = [line.split() for line in status if line.startswith('VmHWM:')]
            _, peak, unit = values
            if unit != 'kB' or int(peak) <= 0:
                raise ValueError('invalid VmHWM')
            row['daemon_peak_kib'] = int(peak)

        attempt('daemon-memory', measure_daemon)

    for producer, decoder in itertools.permutations(programs, 2):
        both_peers = producer in peer_names and decoder in peer_names
        if both_peers and producer.split('-')[0] == decoder.split('-')[0]:
            continue
        if producer not in peer_names and decoder not in peer_names:
            continue
        for case in CASES:
            def decode(row):
                if not programs[decoder] or (producer, case) not in streams:
                    raise ValueError('decoder or stream unavailable')
                execute(row, work, decoder, 'decode', streams[producer, case])

            attempt('peer-cross' if both_peers else 'native-cross', decode,
                    producer=producer, decoder=decoder, case=case)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('export', type=Path)
    parser.add_argument('--ycxx', type=Path)
    parser.add_argument('--stock', action='store_true')
    args = parser.parse_args()
    if sys.platform != 'linux' or platform.machine() != 'x86_64':
        parser.error('requires Linux x86-64')
    if args.stock and not args.ycxx:
        parser.error('--stock requires --ycxx')
    if args.ycxx:
        world = Env(str(args.ycxx.resolve()))
        try:
            return matrix(world.scope, args, world)
        finally:
            world.close()
    with tempfile.TemporaryDirectory() as directory:
        return matrix(Path(directory), args, None)


if __name__ == '__main__':
    sys.exit(int(not main()))
