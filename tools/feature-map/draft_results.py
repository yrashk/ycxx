"""Validate driver reports and assemble a portable snapshot of draft test results."""
import argparse
import csv
import hashlib
import json
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO))
from tests.driver.discover import kind_of

KINDS = {'accept', 'reject', 'pp', 'run'}
PASSING = {'PASS', 'XPASS'}
OUTCOMES = PASSING | {'FAIL', 'XFAIL', 'UNSUPPORTED'}
BUILD_REVISION = re.compile(r'\(git ([0-9a-f]{9,40})(-dirty)?, \d{4}-\d{2}-\d{2}\)\Z')


def inventory(repo):
    """Return test paths, every pinned example, and the fingerprint of the suite and its inputs."""
    root = repo / 'tests/draft'
    manifest = root / 'examples.tsv'
    with manifest.open(newline='') as f:
        rows = list(csv.DictReader(f, delimiter='\t'))
    if not rows or len({r['id'] for r in rows}) != len(rows):
        raise ValueError('examples.tsv must contain one row per pinned example')
    expected = {f'{r["id"]}.{r["result"]}.cpp' for r in rows if r['result'] in KINDS}
    if any(r['result'] not in KINDS and (r['result'] != 'skip' or not r['reason'].strip()) for r in rows):
        raise ValueError('examples.tsv must provide a test kind or a skip reason for every example')
    files = sorted(p for p in root.rglob('*') if p.is_file() and (p.parent != root or kind_of(p)))
    suites = [p for p in files if kind_of(p)]
    paths = {p.name: p.relative_to(repo / 'tests').as_posix() for p in suites}
    if len(suites) != len(expected) or paths.keys() != expected:
        raise ValueError('generated draft tests do not match examples.tsv')

    digest = hashlib.sha256()
    for path in [root / 'PINS', manifest, *files]:
        digest.update(path.relative_to(root).as_posix().encode() + b'\0')
        digest.update(hashlib.sha256(path.read_bytes()).digest())

    examples = [{'id': r['id'], 'clause': r['subclause'], 'source': r['source'], 'kind': r['result'],
                 'test': paths.get(f'{r["id"]}.{r["result"]}.cpp'),
                 'harness': (r['reason'] or None) if r['result'] != 'skip' else None,
                 'skip_reason': r['reason'] if r['result'] == 'skip' else None}
                for r in rows]
    tests = {e['test']: e['clause'] for e in examples if e['test'] is not None}
    return tests, examples, digest.hexdigest()


def verify_results(tests, outcomes):
    missing, extra = tests.keys() - outcomes.keys(), outcomes.keys() - tests.keys()
    if missing or extra:
        problems = []
        if missing:
            problems.append(f'{len(missing)} missing, including {min(missing)}')
        if extra:
            problems.append(f'{len(extra)} unexpected, including {min(extra)}')
        raise ValueError('draft report has ' + '; '.join(problems))
    for test, code in outcomes.items():
        if code not in OUTCOMES:
            raise ValueError(f'{test}: no conformance verdict ({code})')


def verify_compiler_revision(source, version, revision):
    if version is None:  # Legacy reports and release builds can omit Git metadata.
        return
    if not isinstance(version, str):
        raise ValueError(f'{source}: invalid compiler version')
    build = BUILD_REVISION.search(version)
    if build:
        compiler_revision, compiler_dirty = build.groups()
        if compiler_dirty:
            raise ValueError(f'{source}: compiler was built from a dirty checkout at {compiler_revision}')
        if not revision.startswith(compiler_revision):
            raise ValueError(f'{source}: compiler revision {compiler_revision} does not match {revision}')


def collect(repo, paths, host, revision):
    tests, _, fingerprint = inventory(repo)
    outcomes = {}
    for path in paths:
        report = json.loads(path.read_text())
        meta = report['meta']
        if (meta.get('compiler under test'), meta.get('target host'), meta.get('revision'), meta.get('dirty')) != (
                'ycxx', host, revision, False):
            raise ValueError(f'{path}: expected a clean ycxx run for {host} at {revision}')
        verify_compiler_revision(path, meta.get('ycxx'), revision)
        for result in report['tests']:
            name = result['name']
            if not name.startswith('draft/'):
                continue
            if name in outcomes:
                raise ValueError(f'duplicate outcome for {name} in {path}')
            outcomes[name] = result['code']
    verify_results(tests, outcomes)
    return {'host': host, 'revision': revision, 'suite': fingerprint, 'results': outcomes}


def load(repo, path, host):
    tests, examples, fingerprint = inventory(repo)
    snapshot = json.loads(path.read_text())
    if snapshot['host'] != host or not re.fullmatch(r'[0-9a-f]{40}', snapshot['revision']):
        raise ValueError(f'{path}: invalid draft measurement provenance for {host}')
    if snapshot['suite'] != fingerprint:
        raise ValueError(f'{path}: measured draft suite differs from the checkout')
    outcomes = snapshot['results']
    verify_results(tests, outcomes)
    return summarize(tests, examples, outcomes, snapshot['revision'])


def unmeasured(repo):
    tests, examples, _ = inventory(repo)
    return summarize(tests, examples, {}, None)


def site_results(repo, path, host, cases, revision):
    """Prefer the complete archive for this revision, then the verified feature measurement."""
    if path:
        archive = load(repo, path, host)
        if cases is None or archive[1]['revision'] == revision:
            return archive
    if cases is None:
        return unmeasured(repo)

    tests, examples, _ = inventory(repo)
    outcomes = {name: cases[name] for name in tests if name in cases}
    return summarize(tests, examples, outcomes, revision)


def summarize(tests, examples, outcomes, revision):
    totals = Counter(tests[name] for name in (outcomes if revision else tests))
    passing = Counter(tests[name] for name, code in outcomes.items() if code in PASSING)
    clauses = {c: (passing[c] if revision else None, n) for c, n in totals.items()}
    return clauses, {'revision': revision, 'outcomes': dict(Counter(outcomes.values())),
                     'pinned_examples': len(examples), 'skipped': len(examples) - len(tests),
                     'unmeasured': len(tests) - len(outcomes),
                     'example_results': [e | {'outcome': outcomes.get(e['test'])} for e in examples]}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--host', required=True)
    ap.add_argument('--revision', required=True)
    ap.add_argument('reports', type=Path, nargs='+')
    args = ap.parse_args()
    try:
        revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=REPO, text=True).strip()
        if revision != args.revision:
            raise ValueError(f'checkout is {revision}, expected {args.revision}')
        snapshot = collect(REPO, args.reports, args.host, args.revision)
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as e:
        ap.exit(1, f'draft coverage: {e}\n')
    print(json.dumps(snapshot, sort_keys=True, separators=(',', ':')))


if __name__ == '__main__':
    main()
