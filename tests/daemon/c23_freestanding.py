"""Report freestanding C23 stage results, including failures (#3425, #4308).

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_freestanding.py build/bin/ycxx out.json.gz

No programs are executed. A matched rejection means the driver markers
matched, not that the diagnostic explains the intended constraint.
Every profile is forced once per target. A fixture selector is recorded
separately so disagreements stay visible in the raw totals (#4848).
"""
import argparse
from collections import Counter
import gzip
from hashlib import sha256
import json
from pathlib import Path
import shlex
import subprocess
import sys
from types import SimpleNamespace

TESTS = Path(__file__).resolve().parents[1]
if __name__ == '__main__':
    sys.path.insert(0, str(TESTS.parent))
from tests.driver.discover import C23_ROOTS, directives_of, kind_of
from tests.driver.kinds import (ANGLED_INCLUDE, CXX_ONLY_DIRECTIVES, QUOTED_INCLUDE, Unresolved, draft_units,
                                expected_errors, has_pp_expectations, verdict_problems, with_headers)

TARGETS = ('x86_64-pc-linux-gnu', 'aarch64-unknown-linux-gnu', 'arm64-apple-darwin')
MODES = ('spec', 'gcc', 'clang')
STAGES = {'accept': ('accept',), 'reject': ('reject',), 'run': ('run-syntax', 'run-object')}


def checked_path(root, name):
    if root.is_symlink():
        raise ValueError(f'symlinked input root: {root}/{name}')
    rel = Path(name)
    if rel.is_absolute() or '..' in rel.parts or not any(rel.is_relative_to(base) for base in C23_ROOTS):
        raise ValueError(f'unsafe input path: {name}')
    path = root
    for part in rel.parts:
        path /= part
        if path.is_symlink():
            raise ValueError(f'symlink in input path: {name}')
    return path


def read_input(root, name):
    path = checked_path(root, name)
    if not path.is_file():
        raise ValueError(f'missing input: {name}')
    return path.read_bytes()


def ordered_inputs(path, directives):
    """Use the native driver's direct sibling checks for C23 manifests."""
    if 'DRAFT-UNIT' not in directives:
        return []
    incompatible = CXX_ONLY_DIRECTIVES | {'PEER', 'PEER-WITH'}
    if kind_of(path) != 'run' or incompatible & directives.keys() or has_pp_expectations(directives):
        raise ValueError(f'invalid ordered C23 run: {path}')
    try:
        units = draft_units(SimpleNamespace(path=path, standard='c23', directives=directives))
    except Unresolved as error:
        raise ValueError(f'{path}: {error}') from error
    if not any(role is None for _, role in units):
        raise ValueError(f'no C translation units: {path}')
    return units


def manifest(root):
    """Hash roots and literal quoted includes, including transitive companions."""
    pending = []
    for base in C23_ROOTS:
        directory = checked_path(root, base)
        if not directory.is_dir():
            raise ValueError(f'missing corpus: {base}')
        for path in directory.rglob('*'):
            if path.is_symlink():
                raise ValueError(f'symlink in corpus: {path}')
            if path.suffix == '.c' and kind_of(path) in STAGES:
                pending.append(path.relative_to(root))
    hashes = {}
    while pending:
        rel = pending.pop()
        if rel.as_posix() in hashes:
            continue
        data = read_input(root, rel)
        hashes[rel.as_posix()] = sha256(data).hexdigest()
        text = data.decode('utf-8')
        if rel.suffix == '.c' and kind_of(rel) in STAGES:
            for companion, _ in ordered_inputs(root / rel, directives_of(text)):
                pending.append(rel.with_name(companion.name))
        for header in QUOTED_INCLUDE.findall(text):
            pending.append(rel.parent / header)
    return dict(sorted(hashes.items()))


def verify_inputs(root, hashes):
    for name, digest in hashes.items():
        if sha256(read_input(root, name)).hexdigest() != digest:
            raise ValueError(f'changed input: {name}')


def stage_inputs(root, dest, hashes):
    verify_inputs(root, hashes)
    for name in hashes:
        path = checked_path(dest, name)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open('xb') as stream:
            stream.write(read_input(root, name))
    verify_inputs(dest, hashes)


def fixtures(root, hashes):
    for name in hashes:
        path = root / name
        kind = kind_of(path)
        if path.suffix != '.c' or kind not in STAGES:
            continue
        text = path.read_text(encoding='utf-8')
        directives = directives_of(text)
        flags = shlex.split(' '.join(directives.get('FLAGS', [])))
        selectors = [flag for flag in flags if flag.startswith('-fcompat=')]
        profile = selectors[0].removeprefix('-fcompat=') if selectors else None
        if selectors:
            if len(selectors) != 1 or profile not in MODES:
                raise ValueError(f'invalid profile for {name}: {selectors}')
            flags.remove(selectors[0])
        if set(flags) - {'-pedantic-errors', '-Werror', '-D_POSIX_C_SOURCE=200809L'}:
            raise ValueError(f'unhandled flags for {name}: {flags}')
        # N3096 §5.1.1.1. Each separately translated source contributes
        # a syntax check and an object. The manifest supplies the flags.
        units = ordered_inputs(path, directives)
        sources = [path.with_name(unit.name) for unit, role in units if role is None] if units else [path]
        for source in sources:
            source_name = source.relative_to(root).as_posix()
            markers = expected_errors(with_headers(source, flags), compiler='ycxx', standard='c23',
                                      pp_literals=bool(units))
            if bool(markers) != (kind == 'reject'):
                raise ValueError(f'inconsistent diagnostic markers: {source_name}')
            content = text if source == path else source.read_text(encoding='utf-8')
            options = flags if ANGLED_INCLUDE.search(content) else [*flags, '-nostdinc']
            yield source_name, kind, options, markers, profile


def signature(blob, target):
    if target == TARGETS[2]:
        # MH_MAGIC_64, CPU_TYPE_ARM64, MH_OBJECT
        return len(blob) >= 32 and blob[:8] == bytes.fromhex('cffaedfe0c000001') and blob[12:16] == b'\1\0\0\0'
    # Little endian ELF64 ET_REL plus e_machine
    return (len(blob) >= 64 and blob[:6] == b'\x7fELF\2\1' and blob[16:18] == b'\1\0'
            and int.from_bytes(blob[18:20], 'little') == (62 if target == TARGETS[0] else 183))


def measure(world, env, args, expected, target, obj):
    obj.unlink(missing_ok=True)
    try:
        status, out, err = world.cxx(args, world.scope, env, timeout=60)
    except subprocess.TimeoutExpired:
        return dict(status='timeout', issues=['timeout'], outcome='infrastructure'), None
    result = SimpleNamespace(status=status, stdout=out.decode(errors='replace'), stderr=err.decode(errors='replace'))
    issues, actual = verdict_problems(SimpleNamespace(repo=world.scope), result, expected, world.scope)
    blob = obj.read_bytes() if obj.exists() else b''
    if '-c' in args and not signature(blob, target):
        issues.append('missing or invalid target object')
    diagnostic = result.stderr + result.stdout
    missing = any(message in diagnostic for message in
                  ('no readable header', 'file not found', 'No such file or directory'))
    if status not in (0, 1) or (status == 1 and (not actual or missing)):
        outcome = 'infrastructure'
        issues.append('unavailable input' if missing else 'abnormal or unlocated compiler failure')
    else:
        outcome = 'fail' if issues else 'pass'
    return dict(status=status, issues=issues, outcome=outcome, stdout=result.stdout, stderr=result.stderr,
                sha256=sha256(blob).hexdigest() if blob else None), (status, out, err, blob)


def run(world, target, mode, cases):
    rows = []
    counts = Counter()
    obj = world.scope / 'result.o'
    for name, kind, flags, markers, profile in cases:
        corpus = name.split('/')[0]
        for stage in STAGES[kind]:
            action = ['-c', name, '-o', obj.name] if stage == 'run-object' else ['-fsyntax-only', name]
            args = [f'--target={target}', f'-fcompat={mode}', '-std=c23', '-ffreestanding', *flags, *action]
            locations = [[str(Path(file).relative_to(world.scope.resolve())), line, col]
                         for file, line, col in sorted(markers, key=lambda m: (m[0], m[1], m[2] or 0))]
            row = dict(stage=stage, name=name, args=args, expected='reject' if markers else 'success',
                       expected_locations=locations, fixture_profile=profile)
            pair = []
            for key, env in [('cold', world.cold), ('resident', world.daemon)]:
                row[key], raw = measure(world, env, args, markers, target, obj)
                pair.append(raw)
                counts[corpus, stage, key] += row[key]['outcome'] == 'pass'
            infra = any(row[key]['outcome'] == 'infrastructure' for key in ('cold', 'resident'))
            row['identical'] = not infra and pair[0] == pair[1]
            counts[corpus, stage, 'attempted'] += 1
            counts[corpus, stage, 'infrastructure'] += infra
            counts[corpus, stage, 'identical'] += row['identical']
            passed = row['identical'] and row['cold']['outcome'] == 'pass'
            counts[corpus, stage, 'both'] += passed
            if profile is not None and profile != mode:
                counts[corpus, stage, 'different_profile'] += 1
                counts[corpus, stage, 'different_profile_failed'] += not passed
            rows.append(row)
    summary = {base.parts[0]: {stage: {key: counts[base.parts[0], stage, key]
                                       for key in ('attempted', 'infrastructure', 'cold', 'resident', 'both', 'identical',
                                                   'different_profile', 'different_profile_failed')}
                               for stages in STAGES.values() for stage in stages} for base in C23_ROOTS}
    print(target, mode, json.dumps(summary), flush=True)
    return dict(target=target, profile=mode, summary=summary, rows=rows)


def run_matrix(world, cases):
    # A first-profile restart must be observable too.
    (world.scope / 'warmup.c').write_text('int main(void) { return 0; }\n')
    if world.cxx(['-nostdinc', '-fsyntax-only', 'warmup.c'], world.scope, world.daemon, timeout=60)[0]:
        raise RuntimeError('daemon warmup failed')
    pid = world.pid()
    if pid is None:
        raise RuntimeError('no resident daemon after warmup')
    for target in TARGETS:
        for mode in MODES:
            result = run(world, target, mode, cases)
            world.same_daemon('C23 cross', pid)
            yield result


def main():
    from process import Env, failures

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ycxx', type=Path)
    parser.add_argument('report', type=Path, help='new gzip-compressed JSON file')
    args = parser.parse_args()
    binary = args.ycxx.resolve(strict=True)
    hashes = manifest(TESTS)
    # Sparse checkouts and locally deleted roots must not shrink the denominator.
    tracked = subprocess.check_output(['git', 'ls-files', '-z', '--', *C23_ROOTS], cwd=TESTS).decode().split('\0')
    for name in tracked:
        if name.endswith('.c') and kind_of(Path(name)) in STAGES and name not in hashes:
            raise ValueError(f'missing tracked fixture: {name}')
    data = dict(checkout=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=TESTS, text=True).strip(),
                binary=str(binary), binary_sha256=sha256(binary.read_bytes()).hexdigest(),
                inputs=hashes, results=[], complete=False)
    with gzip.open(args.report, 'xt', encoding='utf-8') as report:
        world = Env(str(binary))
        try:
            stage_inputs(TESTS, world.scope, hashes)
            cases = list(fixtures(world.scope, hashes))
            if not cases:
                raise ValueError('empty C23 sweep')
            data['results'].extend(run_matrix(world, cases))
            verify_inputs(world.scope, hashes)
            if manifest(TESTS) != hashes or sha256(binary.read_bytes()).hexdigest() != data['binary_sha256']:
                raise ValueError('inputs changed during sweep')
            data['complete'] = True
        finally:
            # Env.close queries the current daemon before shutdown.
            # A replaced daemon's historical PID could have been recycled.
            world.pids.clear()
            world.close()
            data['daemon_failures'] = failures
            json.dump(data, report)
    return int(bool(failures) or any(not row['identical'] or row['cold']['outcome'] != 'pass'
                                     for result in data['results'] for row in result['rows']))


if __name__ == '__main__':
    sys.exit(main())
