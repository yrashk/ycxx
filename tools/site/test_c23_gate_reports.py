#!/usr/bin/env python3
"""Independent, offline six-lane publication controls (#5039)."""

from collections import Counter
import gzip
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
import warnings
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sitegen.c23_gate_reports import collect_gate  # noqa: E402


REV = 'a' * 40
OTHER = 'b' * 40
RUN = 'own/c23/portable/check.run.c'
ONLY = 'own/c23/selected/check.run.c'
KNOWN = 'wg14/c23/diagnostics/atomic.accept.c'
SPLICE = 'own/c23/preprocess/phase2/space-before-newline.pp.c'
DIAG = 'expected a supported C type specifier'
KEY = 'gcc-resident'
REPORT = KEY + '/report.json.gz'
PLAN = KEY + '/plan.txt'


def receipt(profile, resident):
    cmd = ('tools/test --no-state --require-oracles --c23-gate --c23-compat ' + profile +
           ' -j2 --timeout 120 core own/c23 wg14/c23')
    version = f'ycxx 0.0.1 (git {REV[:9]}, 2026-12-17)'
    cold = dict(pid=None, executed=[61, 61], root='executed')
    meta = {'stages': 'core', 'branch': 'main', 'commit': REV[:12],
            'revision': REV, 'dirty': False, 'compiler under test': 'ycxx', 'target host': 'linux-x86_64',
            'ycxx': version, 'ycxx (c23)': version, 'command': cmd + (' --daemon' if resident else ''),
            'c23 profile': profile, 'c23 requested lifecycle': 'private' if resident else 'cold',
            'c23 start': dict(pid='41', executed=[61, 0], root='reused') if resident else cold.copy(),
            'c23 end': dict(pid='41', executed=[0, 0], root='reused') if resident else cold.copy()}

    def run(name):
        return dict(name=name, standard='c23', stage='core', kind='run', code='PASS', error='',
                    steps=['build exit 0 0.01s', 'run exit 0 0.00s'], c23_invocations=[['-fcompat=' + profile]])

    selected = run(ONLY)
    if profile != 'clang':
        selected.update(code='UNSUPPORTED', steps=[], c23_invocations=[],
                        error=f'fixture requires -fcompat=clang, selected -fcompat={profile}')
    failed = dict(name=KNOWN, standard='c23', stage='core', kind='accept', code='FAIL',
                  error='rejected (exit 1), expected to be accepted', first_error=DIAG,
                  steps=['syntax exit 1 0.01s'], c23_invocations=[['-fcompat=' + profile]],
                  output=f'tests/{KNOWN}:1:1: error: {DIAG}\n')
    return dict(meta=meta, tests=[run(RUN), selected, failed])


def bundle(reports):
    # Regenerate summaries, plan names and digests even for deliberately altered evidence.
    files, lanes = {}, {}
    for key, report in reports.items():
        rows = report['tests']
        counts = Counter(r['code'] for r in rows)
        raw = json.dumps({'counts': counts, **report}).encode()
        lanes[key] = dict(total=len(rows), passed=counts['PASS'], failed=counts['FAIL'],
                          excluded=counts['UNSUPPORTED'], executed=counts['PASS'] + counts['FAIL'],
                          stages=Counter(r['kind'] + '/' + r['code'] for r in rows),
                          peer_differences_within_failures=sum(r['name'] == SPLICE and r['code'] == 'FAIL'
                                                               for r in rows),
                          sha256=sha256(raw).hexdigest())
        files[key + '/report.json.gz'] = gzip.compress(raw)
        files[key + '/driver.log'] = ('%d FAIL\n' % counts['FAIL']).encode()
        files[key + '/plan.txt'] = (f'# core: {len(rows)} tests, ~{len(rows)}.0s\n' +
                                    ''.join(r['name'] + '\t1.00s\n' for r in rows)).encode()
    files['summary.json'] = json.dumps(dict(revision=REV, lanes=lanes)).encode()
    return files


def archive(files, duplicate=None):
    data = BytesIO()
    with ZipFile(data, 'w') as out:
        for name, content in files.items():
            out.writestr(name, content)
        if duplicate:
            with warnings.catch_warnings():
                warnings.simplefilter('ignore', UserWarning)
                out.writestr(duplicate, files[duplicate])
    return data.getvalue()


class GateReports(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo = Path(temp.name)
        tests = self.repo / 'tests'
        main = '// EXIT: 0\nint main(void) { return 0; }\n'
        for name, source in ((RUN, main), (ONLY, '// FLAGS: -fcompat=clang -pedantic-errors\n' + main),
                             (KNOWN, '_Atomic(int) n;\n')):
            path = tests / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(source)
        self.baseline = tests / 'features/c23-linux.tsv'
        self.baseline.parent.mkdir()
        self.baseline.write_text(f'*\t{RUN}\nclang\t{ONLY}\n*\t{KNOWN}\tall #3423 1:1 {DIAG}\n')
        self.reports = {p + '-' + m: receipt(p, m == 'resident')
                        for p in ('spec', 'gcc', 'clang') for m in ('cold', 'resident')}

    def invalid(self, files):
        with self.assertRaises(ValueError):
            collect_gate(self.repo, REV, archive(files))

    def test_separate_exclusions_and_failures(self):
        self.reports[KEY]['tests'].reverse()
        results = collect_gate(self.repo, REV, archive(bundle(self.reports)))
        self.assertEqual(set(results), set(self.reports))
        for lane, result in results.items():
            self.assertEqual(tuple(result[k] for k in ('passed', 'failed', 'excluded', 'total')),
                             (2, 1, 0, 3) if lane.startswith('clang-') else (1, 1, 1, 3))

    def test_missing_extra_and_replayed_lanes(self):
        rest = {k: v for k, v in self.reports.items() if k != KEY}
        self.invalid(bundle(rest))
        self.invalid(bundle({**self.reports, 'extra': self.reports[KEY]}))
        for other in ('gcc-cold', 'spec-resident'):
            with self.subTest(other=other):
                self.invalid(bundle({**rest, KEY: self.reports[other]}))

    def test_inventory_even_with_matching_plans_and_summaries(self):
        rows = self.reports[KEY]['tests']
        ok, excluded, failed = rows
        alien = dict(ok, name='own/c23/other/check.run.c')
        for replacement in ([ok, failed], [ok, excluded], [ok, ok, failed], [alien, excluded, failed],
                            [*rows, alien], [*rows, ok], [dict(ok, name=ONLY), dict(excluded, name=RUN), failed]):
            with self.subTest(names=[r['name'] for r in replacement]):
                self.reports[KEY]['tests'] = replacement
                self.invalid(bundle(self.reports))

    def test_trusted_selector_and_baseline(self):
        files = bundle(self.reports)
        path = self.repo / 'tests' / ONLY
        path.write_text(path.read_text().replace('compat=clang', 'compat=gcc'))
        self.invalid(files)
        self.baseline.write_text(self.baseline.read_text().replace('clang', 'gcc'))
        self.invalid(files)

    def test_lane_metadata(self):
        meta = self.reports[KEY]['meta']
        for field, value in [('revision', OTHER), ('compiler under test', 'clang'), ('dirty', True),
                             ('target host', 'linux-arm64'), ('c23 profile', 'spec'),
                             ('c23 requested lifecycle', 'cold'), ('command', meta['command'].replace('gcc', 'spec')),
                             ('command', meta['command'].removesuffix(' --daemon')),
                             ('ycxx (c23)', meta['ycxx (c23)'].replace(REV[:9], OTHER[:9])),
                             ('c23 start', None), ('c23 end', dict(meta['c23 end'], pid='42')),
                             ('c23 end', dict(meta['c23 end'], executed=[0, 1]))]:
            with self.subTest(field=field, value=value):
                self.reports[KEY]['meta'] = {**meta, field: value}
                self.invalid(bundle(self.reports))

    def test_case_receipts(self):
        rows = self.reports[KEY]['tests']
        for i, patch in [(0, dict(code='XPASS')), (0, dict(stage='nightly')), (0, dict(standard='c++26')),
                         (0, dict(kind='accept')), (0, dict(steps=rows[0]['steps'][:1])),
                         (0, dict(c23_invocations=[])), (0, dict(c23_invocations=[['-fcompat=gcc'], ['-fcompat=spec']])),
                         (1, dict(error='tool missing')), (1, dict(steps=['build exit 0 0.01s'])),
                         (1, dict(c23_invocations=[['-fcompat=gcc']])), (2, dict(first_error='different')),
                         (2, dict(output='')), (2, dict(steps=['syntax exit 139 0.01s']))]:
            with self.subTest(row=i, patch=patch):
                changed = rows.copy()
                changed[i] = {**rows[i], **patch}
                self.reports[KEY]['tests'] = changed
                self.invalid(bundle(self.reports))

    def test_forged_lane_counts(self):
        self.reports[KEY]['counts'] = {'PASS': 2, 'FAIL': 1}
        self.invalid(bundle(self.reports))

    def test_summary_and_revision(self):
        files = bundle(self.reports)
        with self.assertRaises(ValueError):
            collect_gate(self.repo, OTHER, archive(files))
        for field, value in [('sha256', '0' * 64), ('total', 4), ('executed', 3), ('passed', 2), ('failed', 0),
                             ('excluded', 0), ('peer_differences_within_failures', 1), ('stages', {})]:
            with self.subTest(field=field):
                summary = json.loads(files['summary.json'])
                summary['lanes'][KEY][field] = value
                self.invalid({**files, 'summary.json': json.dumps(summary).encode()})
        summary = json.loads(files['summary.json'])
        self.invalid({**files, 'summary.json': json.dumps({**summary, 'revision': OTHER}).encode()})

    def test_plan_rejects_extra_columns(self):
        files = bundle(self.reports)
        duration = b'\t1.00s'
        for extra in (b'\t', b'\tunexpected'):
            for columns in (extra + duration, duration + extra):
                with self.subTest(columns=columns):
                    plan = files[PLAN].replace(duration, columns, 1)
                    self.invalid({**files, PLAN: plan})

    def test_splice_difference_requires_exact_delta(self):
        source = self.repo / 'tests' / SPLICE
        source.parent.mkdir(parents=True)
        source.write_text('// PP-EXPECT: int after = 5;\n#include "space-before-newline.h"\n')
        source.with_suffix('').with_suffix('.h').write_text(
            '/* splice *\\\t\n/\nint exposed = __LINE__;\n// */\nint after = __LINE__;\n')
        with self.baseline.open('a') as baseline:
            baseline.write(f'*\t{SPLICE}\tpeers #4061 splice\n')
        error = '-E output differs from PP-EXPECT'
        delta = ('[check: -E output: 5 token(s) expected, 10 token(s) reported]\n'
                 '--- expected\n+++ ycxx\n@@ -1,2 +1,7 @@\n+int\n+exposed\n+=\n+3\n+;\n int\n after\n')
        for lane, report in self.reports.items():
            profile = lane.split('-')[0]
            row = dict(name=SPLICE, standard='c23', stage='core', kind='preprocess', code='PASS', error='',
                       steps=[f'ycxx -E {source.name} exit 0 0.00s'], c23_invocations=[['-fcompat=' + profile]])
            if profile != 'spec':
                row.update(code='FAIL', error=error, output=delta + f'FAIL: {error}\n')
            report['tests'].append(row)
        results = collect_gate(self.repo, REV, archive(bundle(self.reports)))
        self.assertEqual(results[KEY]['failed'], 2)
        self.assertEqual(results['spec-cold']['failed'], 1)
        # Preserve the known insertion, token counts and failure line. Alter only a later token.
        row = self.reports[KEY]['tests'][-1]
        row['output'] = delta + '@@ -4,2 +9,2 @@\n-5\n+6\n ;\n' + f'FAIL: {error}\n'
        self.invalid(bundle(self.reports))

    def test_archive_integrity(self):
        files = bundle(self.reports)
        for name in ('summary.json', REPORT, PLAN, KEY + '/driver.log'):
            with self.subTest(missing=name):
                self.invalid({k: v for k, v in files.items() if k != name})
            with self.subTest(duplicate=name), self.assertRaises(ValueError):
                collect_gate(self.repo, REV, archive(files, duplicate=name))
        for key, value in [('summary.json', b'{'), (REPORT, b'bad gzip'), (REPORT, gzip.compress(b'[')),
                           (PLAN, files[PLAN].replace(RUN.encode(), ONLY.encode())),
                           ('spec-cold/../' + REPORT, files[REPORT])]:
            with self.subTest(key=key):
                self.invalid({**files, key: value})
        with self.assertRaises(ValueError):
            collect_gate(self.repo, REV, b'bad zip')


if __name__ == '__main__':
    unittest.main()
