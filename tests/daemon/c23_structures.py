"""Run the 48 native data structure and callback cases on x86-64 Linux (#4401).

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures.py build/bin/ycxx

The JSON lines include all failures. Resident results must match their cold
counterpart byte for byte and come from one daemon across all three profiles.
"""

import json
from pathlib import Path
import platform
import shutil
import subprocess
import sys

from c23_procedural import TARGET
from c23_procedural_edits import execute, require
from c23_procedural_peers import digest, warmup
from process import Env, failures


CORPUS = Path(__file__).resolve().parents[1] / 'own' / 'c23' / 'structures'
PROGRAMS = {name: [f'{name}.c'] for name in ('list', 'tree', 'hash', 'ring', 'evaluator', 'machine', 'sort')}
PROGRAMS['mixed'] = ['mixed/fold.c', 'mixed/summary.c', 'mixed/consumer.cpp']
PROFILES = ('spec', 'gcc', 'clang')
ERRORS = (OSError, subprocess.SubprocessError, ValueError, KeyError, TypeError)


def prepare(work, name):
    # By design: the matrix runs AMD64 Linux executables directly on this host.
    require(sys.platform == 'linux' and platform.machine() == 'x86_64', 'requires x86-64 Linux')
    files = ['config.h', *PROGRAMS[name]]
    if name == 'mixed':
        files.append('mixed/library.h')
    inputs = {}
    for relative in files:
        path = work / relative
        path.parent.mkdir(exist_ok=True)
        shutil.copyfile(CORPUS / relative, path)
        inputs[relative] = digest(path)
    return inputs


def variant(text, layout, signature):
    """Modify the shared declarations for both C providers and the C++ caller."""
    for change, old, new in [(layout, '#define LANES 2', '#define LANES 6'),
                             (signature, 'typedef int Score;', 'typedef long long Score;')]:
        if change:
            require(text.count(old) == 1, f'missing or ambiguous edit point {old}')
            text = text.replace(old, new)
    return text


def flags(profile):
    return [f'--target={TARGET}', '-nostdinc', f'-fcompat={profile}']


def matrix(world):
    passed = 0
    try:
        pid = warmup(world)
    except ERRORS as error:
        pid = None
        reason = str(error)
    work = world.scope / 'structures'
    work.mkdir()
    output = work / 'program'
    for name, sources in PROGRAMS.items():
        # Same paths and bytes across mode and compatibility changes.
        try:
            inputs = prepare(work, name)
        except ERRORS as error:
            inputs = None
            missing = str(error)
        for profile in PROFILES:
            reference = None
            for mode, env in [('cold', world.cold), ('resident', world.daemon)]:
                row = dict(name=name, target=TARGET, profile=profile, mode=mode, passed=False)
                try:
                    if mode == 'resident' and not pid:
                        raise ValueError(reason)
                    if inputs is None:
                        raise ValueError(missing)
                    row['inputs'] = inputs
                    output.unlink(missing_ok=True)
                    args = [*flags(profile), *sources, '-o', output.name]
                    rc, out, err = world.cxx(args, work, env, timeout=60)
                    row.update(compile=rc, stdout=out.decode(errors='replace'), diagnostic=err.decode(errors='replace'))
                    if mode == 'resident':
                        row['pid'] = world.pid()
                        require(row['pid'] == pid, 'resident daemon changed or stopped')
                    require(rc == 0, 'compilation failed')
                    result = out, err, execute(output, 0, row)
                    if mode == 'cold':
                        reference = result
                    else:
                        require(result == reference, 'missing or different cold result')
                    row['passed'] = True
                    passed += 1
                except ERRORS as error:
                    row['error'] = str(error)
                print(json.dumps(row), flush=True)
    return passed == 48 and not failures


if __name__ == '__main__':
    world = Env(str(Path(sys.argv[1]).resolve()))
    try:
        success = matrix(world)
    finally:
        world.close()
    sys.exit(int(not success or bool(failures)))
