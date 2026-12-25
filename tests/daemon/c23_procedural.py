"""Measure the procedural C milestone on x86-64 Linux (#4082).

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural.py build/bin/ycxx

Writes one JSON line per workload, profile and mode. Exit zero requires all
66 runs to succeed and the same daemon to serve the entire resident matrix.
"""

import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

from process import Env, fail, failures


CORPUS = Path(__file__).resolve().parents[1] / 'own' / 'c23' / 'procedural'
TARGET = 'x86_64-pc-linux-gnu'
PROGRAMS = {name: [f'{name}.run.c'] for name in (
    'array-sum', 'binary-search', 'crc32', 'factorial', 'fibonacci', 'gcd',
    'histogram', 'insertion-sort', 'string-compare', 'string-length',
)}
PROGRAMS['mixed'] = ['mixed/minimum.c', 'mixed/maximum.c', 'mixed/consumer.cpp']


def measure(world, work, name, profile, mode):
    row = dict(name=name, target=TARGET, profile=profile, mode=mode, passed=False)
    output = work / f'{name}-{profile}'
    sources = PROGRAMS[name]
    required = sources + (['mixed/range.h'] if name == 'mixed' else [])
    missing = [path for path in required if not (work / path).is_file()]
    if missing:
        row['missing'] = missing
        return row, None

    args = [f'--target={TARGET}', '-nostdinc', f'-fcompat={profile}', *sources, '-o', output.name]
    env = world.cold if mode == 'cold' else world.daemon
    compiled = None
    try:
        output.unlink(missing_ok=True)
        compiled = world.cxx(args, work, env, timeout=60)
        rc, out, err = compiled
        row.update(compile=rc, stdout=out.decode(errors='replace'), diagnostic=err.decode(errors='replace'))
        if rc == 0:
            row['sha256'] = hashlib.sha256(output.read_bytes()).hexdigest()
            run = subprocess.run([output], cwd=work, capture_output=True, timeout=5)
            row.update(exit=run.returncode, run_stdout=run.stdout.decode(errors='replace'),
                       run_stderr=run.stderr.decode(errors='replace'))
            row['passed'] = run.returncode == 0 and not run.stdout and not run.stderr
    except (OSError, subprocess.TimeoutExpired) as error:
        row['error'] = str(error)
    return row, compiled


def matrix(world):
    work = world.scope / 'procedural'
    if CORPUS.is_dir():
        shutil.copytree(CORPUS, work)
    else:
        work.mkdir()
    (work / 'warmup.c').write_text('int main(void) { return 0; }\n')
    try:
        if world.cxx(['-nostdinc', '-fsyntax-only', 'warmup.c'], work, world.daemon, timeout=60)[0]:
            fail('daemon warmup failed')
        pid = world.pid()
    except (OSError, subprocess.TimeoutExpired) as error:
        fail(str(error))
        pid = None

    passed = True
    for name in PROGRAMS:
        for profile in ('spec', 'gcc', 'clang'):
            cold, reference = measure(world, work, name, profile, 'cold')
            resident, actual = measure(world, work, name, profile, 'resident')
            resident['compiler_match'] = reference is not None and reference == actual
            resident['image_match'] = 'sha256' in cold and cold['sha256'] == resident.get('sha256')
            resident['passed'] &= resident['compiler_match'] and resident['image_match']
            for row in (cold, resident):
                print(json.dumps(row), flush=True)
                passed &= row['passed']
    if pid is not None:
        world.same_daemon('procedural C', pid)
    return passed


if __name__ == '__main__':
    world = Env(str(Path(sys.argv[1]).resolve()))
    try:
        success = matrix(world)
    finally:
        world.close()
    sys.exit(int(not success or bool(failures)))
