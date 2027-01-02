"""Independent controls for C23 per-case execution evidence (#3429)."""

from types import SimpleNamespace
import unittest

from tests.driver.c23_gate import check_row


class C23GateRows(unittest.TestCase):
    def setUp(self):
        self.case = SimpleNamespace(id='own/c23/observations/pair.run.c', kind='run',
                                    named_checks=lambda host: ('a', 'b'))

    def report(self, **changes):
        return dict({
            'name': self.case.id,
            'kind': 'run',
            'stage': 'core',
            'standard': 'c23',
            'code': 'PASS',
            'c23_invocations': [['-fcompat=gcc']],
            'steps': ['build exit 0 0.01s', 'run exit 0 0.01s'],
            'checks': {'a': 'PASS', 'b': 'PASS'},
        }, **changes)

    def test_complete_execution(self):
        check_row(self.case, self.report(), 'gcc', ('*', ''))

    def test_missing_execution_evidence(self):
        for field in ('steps', 'c23_invocations', 'checks'):
            row = self.report()
            del row[field]
            with self.subTest(field=field), self.assertRaises(ValueError):
                check_row(self.case, row, 'gcc', ('*', ''))
        with self.assertRaises(ValueError):
            check_row(self.case, self.report(steps=[]), 'gcc', ('*', ''))

    def test_every_invocation_requires_the_selected_profile(self):
        for calls in ([], [[]], [['-O2']], [['-fcompat=clang']],
                      [['-fcompat=gcc'], ['-fcompat=spec']]):
            with self.subTest(calls=calls), self.assertRaises(ValueError):
                check_row(self.case, self.report(c23_invocations=calls), 'gcc', ('*', ''))

    def test_case_pass_cannot_hide_missing_or_unexpected_check_results(self):
        for checks in ({}, {'a': 'PASS'}, {'a': 'PASS', 'b': 'XFAIL'},
                       {'a': 'NOTRUN', 'b': 'PASS'}, {'a': 'PASS', 'b': 'PASS', 'c': 'PASS'}):
            with self.subTest(checks=checks), self.assertRaises(ValueError):
                check_row(self.case, self.report(checks=checks), 'gcc', ('*', ''))

    def test_profile_exclusion_requires_exact_reason_and_no_execution(self):
        reason = 'fixture requires -fcompat=clang, selected -fcompat=gcc'
        excluded = self.report(code='UNSUPPORTED', steps=[], c23_invocations=[], checks={}, error=reason)
        check_row(self.case, excluded.copy(), 'gcc', ('clang', ''))
        for change in ({'error': 'compiler unavailable'},
                       {'error': 'fixture requires -fcompat=spec, selected -fcompat=gcc'},
                       {'steps': ['build exit 0 0.01s']}, {'c23_invocations': [['-fcompat=gcc']]}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                check_row(self.case, {**excluded, **change}, 'gcc', ('clang', ''))


if __name__ == '__main__':
    unittest.main()
