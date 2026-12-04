"""The draft metric requires actual results for the whole pinned inventory."""
import json
import tempfile
import unittest
from pathlib import Path

import draft_results


class DraftResults(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        draft = self.repo / 'tests/draft'
        (draft / 'basic').mkdir(parents=True)
        (draft / 'PINS').write_text('draft = example\n')
        (draft / 'examples.tsv').write_text('id\tsubclause\tresult\n' + ''.join(
            f'basic-{n}\tbasic\taccept\n' for n in range(1, 6)) + 'basic-6\tbasic\tskip\n')
        self.tests = [f'draft/basic/basic-{n}.accept.cpp' for n in range(1, 6)]
        for test in self.tests:
            (self.repo / 'tests' / test).write_text('int x;\n')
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
        a = self.report('a.json', zip(self.tests[:2], codes[:2]))
        b = self.report('b.json', zip(self.tests[2:], codes[2:]))
        path = self.repo / 'snapshot.json'
        path.write_text(json.dumps(self.collect(a, b)))
        counts, meta = draft_results.load(self.repo, path, self.host)
        self.assertEqual(counts, {'basic': (2, 5)})
        self.assertEqual(meta, {'revision': self.revision, 'outcomes': dict.fromkeys(codes, 1), 'skipped': 1})
        (self.repo / 'tests' / self.tests[0]).write_text('int y;\n')
        with self.assertRaisesRegex(ValueError, 'suite differs'):
            draft_results.load(self.repo, path, self.host)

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


if __name__ == '__main__':
    unittest.main()
