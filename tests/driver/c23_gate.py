"""Run the mandatory Linux C23 corpus, including the known failures (#3429).

Run from the checkout root after tools/build --no-tests. Each lane uses
tools/test's own Linux supervisor. Lanes run serially because the driver
replaces the current report and per-test work directories.
"""
import argparse
import gzip
import hashlib
import json
import os
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys

from . import discover, pp_tokens

PROFILES = ('spec', 'gcc', 'clang')
BASELINE = Path('tests/features/c23-linux.tsv')
ROOTS = ('own/c23', 'wg14/c23')
HOST = 'linux-x86_64'


def git(*args):
    return subprocess.check_output(['git', *args], text=True).strip()


def unique(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError(f'duplicate: {key}')
        result[key] = value
    return result


def validate(expected, rows):
    actual = unique((row['name'], row['code']) for row in rows)
    if actual.keys() != expected.keys():
        raise ValueError(f'case set changed: {sorted(actual.keys() ^ expected.keys())}')
    for name, code in actual.items():
        if code != expected[name] or code not in ('PASS', 'FAIL', 'UNSUPPORTED'):
            raise ValueError(f'{name}: expected {expected[name]}, observed {code}')


def protect(base, candidate):
    for name, (profile, previous) in base.items():
        if name not in candidate or candidate[name][0] not in ('*', profile):
            raise ValueError(f'{name}: lost eligible case')
    for name, (profile, failure) in candidate.items():
        if failure and base.get(name) != (profile, failure):
            raise ValueError(f'{name}: new or changed failure')


def parse(text):
    entries = []
    for line in text.splitlines():
        if line.startswith('#'):
            continue
        profile, name, *detail = line.split('\t')
        if profile not in ('*', *PROFILES) or len(detail) > 1:
            raise ValueError(f'invalid baseline: {line}')
        entries.append((name, (profile, detail[0] if detail else '')))
    if not entries:
        raise ValueError('empty C23 baseline')
    return unique(entries)


def inventory(baseline):
    cases = unique((t.id, t) for t in discover.discover(Path('tests').resolve()) if t.standard == 'c23')
    paths = git('ls-files', '--', *('tests/' + root for root in ROOTS)).splitlines()
    tracked = {p.removeprefix('tests/') for p in paths if re.search(r'\.(?:accept|reject|pp|run)\.c$', p)}
    if tracked != cases.keys() or cases.keys() != baseline.keys():
        raise ValueError(f'inventory mismatch: {sorted((tracked ^ cases.keys()) | (cases.keys() ^ baseline.keys()))}')
    for name, case in cases.items():
        selectors = [word.removeprefix('-fcompat=') for line in case.directives.get('FLAGS', [])
                     for word in line.split() if word.startswith('-fcompat=')]
        if (selectors or ['*']) != [baseline[name][0]] or case.stage != 'core' or case.one('TIER') == 'nightly':
            raise ValueError(f'{name}: unexpected profile or stage')
    return cases


def expected_code(expectation, profile):
    selector, failure = expectation
    if selector not in ('*', profile):
        return 'UNSUPPORTED'
    if failure and profile not in {'all': PROFILES, 'peers': ('gcc', 'clang'), 'clang': ('clang',)}[failure.split()[0]]:
        return 'PASS'
    return 'FAIL' if failure else 'PASS'


def check_row(case, row, profile, expectation):
    selector, failure = expectation
    if row['standard'] != 'c23' or row['stage'] != 'core' or row['kind'] != case.kind:
        raise ValueError(f'{case.id}: incorrect stage or language')
    if row['code'] == 'UNSUPPORTED':
        reason = f'fixture requires -fcompat={selector}, selected -fcompat={profile}'
        if row['steps'] or row['error'] != reason or row.get('c23_invocations'):
            raise ValueError(f'{case.id}: invalid profile exclusion')
        return
    calls = row.get('c23_invocations')
    if not calls or any(flags != ['-fcompat=' + profile] for flags in calls) or not row.get('steps'):
        raise ValueError(f'{case.id}: missing execution or incorrect compiler profile')
    if expected_code(expectation, profile) == 'PASS':
        if row.get('checks', {}) != dict.fromkeys(case.named_checks(HOST), 'PASS'):
            raise ValueError(f'{case.id}: lost named observation')
        if case.kind == 'run' and not any(s.startswith('run exit ') for s in row['steps']):
            raise ValueError(f'{case.id}: missing execution')
        return
    scope, issue, detail = failure.split(' ', 2)
    if not re.fullmatch(r'#[0-9]+', issue):
        raise ValueError(f'{case.id}: missing issue')
    if detail.startswith('accept '):
        location = detail.split()[1]
        # Keep the ISO rejection test intact. Both peer modes accept this
        # extension. Only successful syntax checking is the known difference.
        if (case.kind != 'reject' or len(row['steps']) != 1 or
                not row['steps'][0].startswith('syntax exit 0 ') or
                row['error'] != (f'expected an error at tests/{case.id}:{location}: none reported; '
                                 'accepted (exit 0), expected to be rejected')):
            raise ValueError(f'{case.id}: unexpected peer acceptance result')
    elif failure == 'peers #4061 splice' and profile != 'spec':
        # Compare actual tokens. An arbitrary PP-EXPECT mismatch cannot pass.
        output = Path('build/test-work/ycxx') / case.id / ('ycxx-' + case.path.name + '.i')
        if (case.kind != 'preprocess' or len(row['steps']) != 1 or
                not row['steps'][0].startswith(f'ycxx -E {case.path.name} exit 0 ') or
                row['error'] != '-E output differs from PP-EXPECT' or
                pp_tokens.spellings(output.read_text(), preprocessed=True, standard='c23') !=
                pp_tokens.spellings('int exposed = 3; int after = 5;', standard='c23')):
            raise ValueError(f'{case.id}: unexpected splice result')
    elif failure == 'clang #3840 exit 4 expected 7':
        if (case.kind != 'run' or row['error'] != 'exit status 4, expected 7' or
                [s.rsplit(' ', 1)[0] for s in row['steps']] != ['build exit 0', 'run exit 4']):
            raise ValueError(f'{case.id}: changed fixed bool conversion')
    else:
        # The driver also maps a crashed compiler to FAIL. Require an ordinary
        # compile rejection at the known source location with the exact reason.
        step = 'build' if case.kind == 'run' else 'syntax'
        location, diagnostic = detail.split(' ', 1)
        if (row.get('first_error') != diagnostic or
                len(row['steps']) != 1 or not row['steps'][0].startswith(step + ' exit 1 ') or
                f'{case.id}:{location}: error: {diagnostic}\n' not in row['output']):
            raise ValueError(f'{case.id}: changed failure ({issue})')


def probe(exe, profile, resident):
    """Observe the driver lifecycle on either side of the corpus in the same scope."""
    cmd = [exe, '--trace-engine=json', '-std=c23', '-fcompat=' + profile, '-c',
           'tests/own/c23/nested-enum-arguments/observe.run.c', '-o', 'build/test-logs/c23-witness.o']
    executions = []
    for _ in range(2):
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=60, check=True)
        records = [json.loads(line) for line in result.stderr.splitlines()]
        summary, = [r['summary'] for r in records if 'summary' in r]
        root, = [r for r in records if r.get('kind') == 'Build' and r['parent'] == 0]
        count = sum(r.get('outcome') == 'executed' for r in records)
        if count != summary['executed'] or not resident and not count:
            raise ValueError('unexpected cold execution or trace summary')
        executions.append(count)
    pid = None
    if resident:
        if root['outcome'] != 'reused' or executions[-1]:
            raise ValueError('resident probe did not reuse the build')
        status = subprocess.check_output([exe, 'ctl', 'status'], text=True, timeout=30)
        pid, = re.findall(r'^pid: (\d+)$', status, re.MULTILINE)
        if int(pid) <= 1:
            raise ValueError('missing resident compiler')
    return dict(pid=pid, executed=executions, root=root['outcome'])


def lane(directory, profile, mode, baseline, cases, revision):
    cmd = ['tools/test', '--no-state', '--require-oracles', '--c23-gate', '--c23-compat', profile,
           '-j2', '--timeout', '120', 'core', *ROOTS]
    if mode == 'resident':
        cmd.append('--daemon')
    env = os.environ.copy()
    env['YCXX'] = str((Path(env.get('YCXX_BUILD_DIR') or 'build') / 'bin/ycxx').resolve(strict=True))
    for key in ('YCXX_TEST_TARGET', 'YCXX_TEST_SYSROOT', 'YCXX_TEST_EMULATOR'):
        env.pop(key, None)
    env.pop('GITHUB_STEP_SUMMARY', None)  # Publish one table with all six lanes below.
    for key in ('YCXX_TEST_DAEMON', 'YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_RUNTIME_DIR', '_YCXX_TEST_SUPERVISED'):
        env.pop(key, None)
    env['YCXX_FEATURES'] = str(Path('tests/features/c23-gate.txt').resolve())
    plan = subprocess.check_output([*cmd, '--list'], text=True, env=env)
    (directory / 'plan.txt').write_text(plan)
    planned = unique((line.split('\t')[0], None) for line in plan.splitlines() if not line.startswith('#'))
    if planned.keys() != cases.keys():
        raise ValueError(f'plan mismatch: {sorted(planned.keys() ^ cases.keys())}')
    report = Path('build/test-logs/report.json')
    report.unlink(missing_ok=True)
    with (directory / 'driver.log').open('w') as log:
        status = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=env).returncode
    data = report.read_bytes()
    (directory / 'report.json.gz').write_bytes(gzip.compress(data))
    result = json.loads(data, object_pairs_hook=unique)
    meta, rows = result['meta'], result['tests']
    if (meta['revision'] != revision or meta['dirty'] or meta['target host'] != HOST or
            meta['compiler under test'] != 'ycxx' or meta['c23 profile'] != profile or
            meta['c23 requested lifecycle'] != ('private' if mode == 'resident' else 'cold')):
        raise ValueError('wrong revision, compiler, target or lane')
    if meta['c23 start']['pid'] != meta['c23 end']['pid'] or bool(meta['c23 end']['pid']) != (mode == 'resident'):
        raise ValueError('resident compiler missing or changed')
    expected = {name: expected_code(item, profile) for name, item in baseline.items()}
    validate(expected, rows)
    for row in rows:
        check_row(cases[row['name']], row, profile, baseline[row['name']])
    counts = Counter(row['code'] for row in rows)
    if status != int(bool(counts['FAIL'])):
        raise ValueError(f'unexpected driver status {status}')
    differences = sum(row['code'] == 'FAIL' and not baseline[row['name']][1].startswith('all ') for row in rows)
    return dict(peer_differences_within_failures=differences, executed=counts['PASS'] + counts['FAIL'], passed=counts['PASS'], failed=counts['FAIL'],
                excluded=counts['UNSUPPORTED'], total=len(rows), sha256=hashlib.sha256(data).hexdigest(),
                stages=Counter((r['kind'] + '/' + r['code']) for r in rows))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', required=True)
    args = parser.parse_args()
    revision = git('rev-parse', 'HEAD')
    baseline = parse(BASELINE.read_text())
    if git('ls-tree', args.base, '--', str(BASELINE)):
        protect(parse(git('show', f'{args.base}:{BASELINE}')), baseline)
    elif hashlib.sha256(BASELINE.read_bytes()).hexdigest() != '8382cab0554d015f9496a27bcd077bba78ea7eb14274d30af1f86f9bd028df37':
        raise ValueError('unexpected initial C23 baseline')
    cases = inventory(baseline)
    root = Path('build/c23-gate')
    root.mkdir(parents=True, exist_ok=True)
    summary = {}
    for profile in PROFILES:
        for mode in ('cold', 'resident'):
            key = profile + '-' + mode
            directory = root / key
            directory.mkdir(exist_ok=True)
            try:
                summary[key] = lane(directory, profile, mode, baseline, cases, revision)
            except (KeyError, ValueError, OSError, subprocess.CalledProcessError) as error:
                summary[key] = {'error': str(error)}
            print(key, summary[key], flush=True)
    (root / 'summary.json').write_text(json.dumps(dict(revision=revision, lanes=summary), indent=2) + '\n')
    if path := os.getenv('GITHUB_STEP_SUMMARY'):
        with open(path, 'a') as out:
            print('### C23 standalone results (Linux x86-64)\n', file=out)
            print('|Lane|Executed|Pass|Fail|Of which peer differences|Profile exclusions|Total|', file=out)
            print('|---|---:|---:|---:|---:|---:|---:|', file=out)
            for key, item in summary.items():
                if 'error' in item:
                    print(f'|{key}|Invalid evidence||||||', file=out)
                else:
                    print(f"|{key}|{item['executed']}|{item['passed']}|{item['failed']}|"
                          f"{item['peer_differences_within_failures']}|{item['excluded']}|{item['total']}|", file=out)
            print('\nSee the c23-corpus-linux-x86_64 artifact for individual verdicts and logs.', file=out)
    return int(any('error' in item for item in summary.values()))


if __name__ == '__main__':
    sys.exit(main())
