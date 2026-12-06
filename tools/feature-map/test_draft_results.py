"""The draft metric requires actual results for the whole pinned inventory."""
import json
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import draft_results


class DraftResults(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        draft = self.repo / 'tests/draft'
        (draft / 'basic').mkdir(parents=True)
        (draft / 'PINS').write_text('draft = example\n')
        kinds = ('accept', 'reject', 'pp', 'run', 'accept')
        (draft / 'examples.tsv').write_text('id\tsubclause\tsource\tresult\treason\n' + ''.join(
            f'basic-{n}\tbasic\tsource/basic.tex:{n}\t{kind}\t{"expected expansion" if kind == "pp" else ""}\n'
            for n, kind in enumerate(kinds, 1))
            + 'basic.sub-1\tbasic.sub\tsource/basic.tex:6\tskip\tprose only\n')
        self.tests = [f'draft/basic/basic-{n}.{kind}.cpp' for n, kind in enumerate(kinds, 1)]
        for test in self.tests:
            (self.repo / 'tests' / test).write_text('int x;\n')
        self.auxiliary = draft / 'basic/support/part.cpp'
        self.auxiliary.parent.mkdir()
        self.auxiliary.write_text('int auxiliary;\n')
        self.host = 'darwin-arm64'
        self.revision = '1' * 40

    def report(self, name, outcomes, **overrides):
        meta = {'compiler under test': 'ycxx', 'target host': self.host, 'revision': self.revision, 'dirty': False}
        path = self.repo / name
        path.write_text(json.dumps({'meta': meta | overrides, 'tests': [
            {'name': test, 'code': code} for test, code in outcomes]}))
        return path

    def collect(self, *reports):
        return draft_results.collect(self.repo, reports, self.host, self.revision)

    def test_complete_shards_use_observed_verdicts(self):
        codes = ('PASS', 'XPASS', 'FAIL', 'XFAIL', 'UNSUPPORTED')
        version = f'/build/bin/ycxx: ycxx 0.0.1 (git {self.revision[:11]}, 2026-12-05)'
        a = self.report('a.json', zip(self.tests[:2], codes[:2]), ycxx=version)
        b = self.report('b.json', zip(self.tests[2:], codes[2:]), ycxx=version)
        path = self.repo / 'snapshot.json'
        path.write_text(json.dumps(self.collect(a, b)))
        counts, meta = draft_results.load(self.repo, path, self.host)
        self.assertEqual(counts, {'basic': (2, 5)})
        self.assertEqual(meta['revision'], self.revision)
        self.assertEqual(meta['outcomes'], dict.fromkeys(codes, 1))
        self.assertEqual(meta['pinned_examples'], 6)
        self.assertEqual(meta['skipped'], 1)
        self.assertEqual([e['outcome'] for e in meta['example_results']], [*codes, None])
        self.assertEqual(meta['example_results'][2], {'id': 'basic-3', 'clause': 'basic', 'source': 'source/basic.tex:3',
                         'kind': 'pp', 'test': self.tests[2], 'harness': 'expected expansion',
                         'skip_reason': None, 'outcome': 'FAIL'})
        self.assertEqual(meta['example_results'][5], {'id': 'basic.sub-1', 'clause': 'basic.sub', 'source': 'source/basic.tex:6',
                         'kind': 'skip', 'test': None, 'harness': None, 'skip_reason': 'prose only', 'outcome': None})
        self.auxiliary.write_text('int changed;\n')
        with self.assertRaisesRegex(ValueError, 'suite differs'):
            draft_results.load(self.repo, path, self.host)

    def test_unmeasured_inventory_does_not_claim_results(self):
        counts, meta = draft_results.unmeasured(self.repo)
        self.assertEqual(counts, {'basic': (None, 5)})
        self.assertIsNone(meta['revision'])
        self.assertEqual(meta['outcomes'], {})
        self.assertEqual(len(meta['example_results']), 6)
        self.assertTrue(all(e['outcome'] is None for e in meta['example_results']))

    def test_verified_feature_cases_supply_draft_outcomes(self):
        cases = {self.tests[0]: 'PASS', self.tests[2]: 'XFAIL', 'own/sample.run.cpp': 'PASS'}
        counts, meta = draft_results.site_results(self.repo, None, self.host, cases, self.revision)
        self.assertEqual(counts, {'basic': (1, 2)})
        self.assertEqual(meta['revision'], self.revision)
        self.assertEqual(meta['outcomes'], {'PASS': 1, 'XFAIL': 1})
        self.assertEqual(meta['unmeasured'], 3)
        self.assertEqual(meta['skipped'], 1)
        self.assertEqual([e['outcome'] for e in meta['example_results']],
                         ['PASS', None, 'XFAIL', None, None, None])

    def test_matching_archive_precedes_feature_cases(self):
        cases = {self.tests[0]: 'PASS'}
        archive = self.repo / 'snapshot.json'
        report = self.report('complete.json', zip(self.tests, ['XFAIL'] * 4 + ['UNSUPPORTED']))
        snapshot = self.collect(report)
        archive.write_text(json.dumps(snapshot))
        counts, meta = draft_results.site_results(self.repo, archive, self.host, cases, self.revision)
        self.assertEqual(counts, {'basic': (0, 5)})
        self.assertEqual(meta['outcomes'], {'XFAIL': 4, 'UNSUPPORTED': 1})
        self.assertEqual(meta['unmeasured'], 0)

        older = '2' * 40
        archive.write_text(json.dumps(snapshot | {'revision': older}))
        counts, meta = draft_results.site_results(self.repo, archive, self.host, cases, self.revision)
        self.assertEqual(counts, {'basic': (1, 1)})
        self.assertEqual(meta['revision'], self.revision)
        self.assertEqual(meta['unmeasured'], 4)
        counts, meta = draft_results.site_results(self.repo, archive, self.host, None, self.revision)
        self.assertEqual(counts, {'basic': (0, 5)})
        self.assertEqual(meta['revision'], older)

    def test_discoverable_test_requires_manifest_row(self):
        self.auxiliary.rename(self.auxiliary.with_name('unlisted.run.cpp'))
        with self.assertRaisesRegex(ValueError, 'generated draft tests do not match'):
            draft_results.unmeasured(self.repo)

    def test_reports_cannot_omit_or_duplicate_tests(self):
        a = self.report('a.json', [(self.tests[0], 'PASS')])
        with self.assertRaisesRegex(ValueError, '4 missing'):
            self.collect(a)
        with self.assertRaisesRegex(ValueError, 'duplicate outcome'):
            self.collect(a, a)
        outcomes = [*(zip(self.tests, ['PASS'] * 5)), ('draft/extra.accept.cpp', 'PASS')]
        with self.assertRaisesRegex(ValueError, '1 unexpected'):
            self.collect(self.report('extra.json', outcomes))

    def test_reports_need_matching_provenance_and_a_verdict(self):
        outcomes = list(zip(self.tests, ['PASS'] * 5))
        for metadata in ({'target host': 'linux-x86_64'}, {'revision': '2' * 40},
                         {'compiler under test': 'gcc'}, {'dirty': True}):
            with self.subTest(metadata=metadata), self.assertRaisesRegex(ValueError, 'expected a clean ycxx run'):
                self.collect(self.report('wrong.json', outcomes, **metadata))
        for code in ('TIMEOUT', 'UNRESOLVED'):
            with self.subTest(code=code), self.assertRaisesRegex(ValueError, 'no conformance verdict'):
                self.collect(self.report('no-verdict.json', [*outcomes[:-1], (self.tests[-1], code)]))

    def test_build_revision_must_match_in_each_shard(self):
        first = self.report('first.json', [(self.tests[0], 'PASS')])
        outcomes = [(test, 'PASS') for test in self.tests[1:]]
        for revision, problem in (('2' * 9, 'compiler revision .* does not match'),
                                  (self.revision[:9] + '-dirty', 'compiler was built from a dirty checkout')):
            version = f'/build/bin/ycxx: ycxx 0.0.1 (git {revision}, 2026-12-05)'
            with self.subTest(revision=revision), self.assertRaisesRegex(ValueError, problem):
                self.collect(first, self.report('last.json', outcomes, ycxx=version))

    def test_a_release_build_can_omit_its_revision(self):
        outcomes = {test: 'PASS' for test in self.tests}
        report = self.report('release.json', outcomes.items(), ycxx='/bin/ycxx: ycxx 0.0.1')
        self.assertEqual(self.collect(report)['results'], outcomes)



class FeatureMeasurements(unittest.TestCase):
    def test_case_listing_includes_unattributed_and_blocked_observations(self):
        listing = runpy.run_path(str(Path(__file__).with_name('feature-map')))['case_listing']
        case_type = listing.__globals__['CoverageCase']
        discover = listing.__globals__['discover']
        runnable = discover.Test('own/group.run.cpp', Path('group.run.cpp'), 'own', 'run', {'CHECKS': ['first second']})
        blocked = discover.Test('own/blocked.run.cpp', Path('blocked.run.cpp'), 'own', 'run', {'CHECKS': ['unreached']})
        first, second, whole = case_type(runnable, 'first'), case_type(runnable, 'second'), case_type(blocked)
        plan = {case.id: (case, expected) for case, expected in ((first, 'PASS'), (second, 'PASS'), (whole, 'XFAIL'))}
        report = {'cases': {key: expected for key, (_, expected) in plan.items()},
                  'collapsed_checks': {whole.id: {'unreached': 'NOTRUN'}}}
        with patch.dict(listing.__globals__, {'measurement_plan': lambda features, host: plan}):
            rows = {row['id']: row for row in listing([], 'linux-x86_64', {'sample': [(first, 'PASS')]}, {},
                                                     {'example_results': []}, report)}
        self.assertEqual(rows[first.id]['features'], ['sample'])
        self.assertEqual(rows[second.id]['features'], [])
        self.assertEqual(rows[second.id]['outcome'], 'PASS')
        self.assertEqual(rows[whole.id]['checks'], {'unreached': 'NOTRUN'})

    def test_suite_reports_preserve_named_checks_and_require_complete_shards(self):
        collect = runpy.run_path(str(Path(__file__).with_name('feature-map')))['reported_programs']
        revision = '1' * 40
        host = 'darwin-arm64'
        version = f'ycxx 0.0.1 (git {revision[:9]}, 2026-12-05)'
        grouped = 'own/group.run.cpp'
        draft = 'draft/basic/basic-1.accept.cpp'
        done = {'common': 'PASS', 'incomplete': 'XFAIL'}
        record = {'name': grouped, 'code': 'PASS', 'output': 'group transcript', 'checks': done}
        other = {'name': draft, 'code': 'PASS', 'output': ''}
        plan = {grouped: None, draft: None}
        meta = {'compiler under test': 'ycxx', 'target host': host, 'revision': revision, 'dirty': False,
                'ycxx': f'/build/ycxx: {version}; features: run'}
        with tempfile.TemporaryDirectory() as directory:
            first, second = (Path(directory) / name for name in ('first.json', 'second.json'))
            first.write_text(json.dumps({'meta': meta, 'tests': [record]}))
            second.write_text(json.dumps({'meta': meta, 'tests': [other]}))
            self.assertEqual(collect([first, second], host, revision, plan),
                             (version, {grouped: ('PASS', 'group transcript', done),
                                        draft: ('PASS', '', {})}))
            with self.assertRaisesRegex(ValueError, 'omit 1 programs'):
                collect([first], host, revision, plan)
            with self.assertRaisesRegex(ValueError, 'duplicate outcome'):
                collect([first, first, second], host, revision, plan)
            second.write_text(json.dumps({'meta': meta | {'dirty': True}, 'tests': [other]}))
            with self.assertRaisesRegex(ValueError, 'expected a clean ycxx run'):
                collect([first, second], host, revision, plan)

    def test_compiler_revision_must_match_even_when_all_verdicts_match(self):
        read = runpy.run_path(str(Path(__file__).with_name('feature-map')))['read_measurements']
        revision = '1' * 40
        host = 'linux-x86_64'
        test_id = 'draft/basic/basic-1.accept.cpp'
        outcomes = {test_id: 'PASS'}
        report = {'commit': revision, 'host': host, 'plan': 'plan digest', 'cases': outcomes}
        with tempfile.TemporaryDirectory() as directory, patch.dict(read.__globals__, {
                'git_head': lambda _: revision, 'plan_digest': lambda _: report['plan'],
                'measurement_plan': lambda features, target: {test_id: (None, 'PASS')},
        }):
            path = Path(directory) / 'measurement.json'
            for compiler in ({}, {'compiler': 'ycxx 0.0.1'},
                             {'compiler': f'ycxx 0.0.1 (git {revision[:9]}, 2026-12-05)'}):
                with self.subTest(compiler=compiler):
                    path.write_text(json.dumps(report | compiler))
                    self.assertEqual(read(path, [], host), outcomes)
            for build, reason in (('2' * 9, 'compiler revision .* does not match'),
                                  (revision[:9] + '-dirty', 'compiler was built from a dirty checkout')):
                with self.subTest(build=build), self.assertRaisesRegex(ValueError, reason):
                    path.write_text(json.dumps(report | {'compiler': f'ycxx 0.0.1 (git {build}, 2026-12-05)'}))
                    read(path, [], host)


if __name__ == '__main__':
    unittest.main()
