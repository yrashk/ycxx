"""Validate driver reports and assemble a portable snapshot of draft test results."""
import argparse
import csv
import hashlib
import json
import re
import subprocess
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PASSING = {'PASS', 'XPASS'}
OUTCOMES = PASSING | {'FAIL', 'XFAIL', 'UNSUPPORTED'}


def inventory(repo):
    """Return the path-to-clause map, number of skipped examples and suite fingerprint."""
    root = repo / 'tests/draft'
    with (root / 'examples.tsv').open(newline='') as f:
        rows = list(csv.DictReader(f, delimiter='\t'))
    expected = {f'{r["id"]}.{r["result"]}.cpp': r['subclause'] for r in rows
                if r['result'] in ('accept', 'reject')}
    skipped = sum(r['result'] == 'skip' for r in rows)
    files = sorted(root.rglob('*.cpp'))
    if (not expected or len({r['id'] for r in rows}) != len(rows) or len(rows) != len(expected) + skipped
            or len(files) != len(expected) or {p.name for p in files} != expected.keys()):
        raise ValueError('generated draft tests do not match examples.tsv')
    digest = hashlib.sha256((root / 'PINS').read_bytes())
    tests = {}
    for p in files:
        test = p.relative_to(repo / 'tests').as_posix()
        tests[test] = expected[p.name]
        digest.update(test.encode() + b'\0' + tests[test].encode() + b'\0')
        digest.update(hashlib.sha256(p.read_bytes()).digest())
    return tests, skipped, digest.hexdigest()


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


def collect(repo, paths, host, revision):
    tests, _, fingerprint = inventory(repo)
    outcomes = {}
    for path in paths:
        report = json.loads(path.read_text())
        meta = report['meta']
        if (meta.get('compiler under test'), meta.get('target host'), meta.get('revision'), meta.get('dirty')) != (
                'ycxx', host, revision, False):
            raise ValueError(f'{path}: expected a clean ycxx run for {host} at {revision}')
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
    tests, skipped, fingerprint = inventory(repo)
    snapshot = json.loads(path.read_text())
    if snapshot['host'] != host or not re.fullmatch(r'[0-9a-f]{40}', snapshot['revision']):
        raise ValueError(f'{path}: invalid draft measurement provenance for {host}')
    if snapshot['suite'] != fingerprint:
        raise ValueError(f'{path}: measured draft suite differs from the checkout')
    outcomes = snapshot['results']
    verify_results(tests, outcomes)
    by_clause = {}
    for name, code in outcomes.items():
        counts = by_clause.setdefault(tests[name], Counter())
        counts[code] += 1
    examples = {c: (sum(counts[p] for p in PASSING), sum(counts.values())) for c, counts in by_clause.items()}
    return examples, {'revision': snapshot['revision'], 'outcomes': dict(Counter(outcomes.values())),
                      'skipped': skipped}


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
