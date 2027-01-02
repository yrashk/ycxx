"""Independent checks for exact C23 case inventories and verdicts (#3429)."""

import unittest

from tests.driver.c23_gate import validate


RUN = 'own/c23/one/check.run.c'
KNOWN = 'own/c23/two/check.run.c'
UNAVAILABLE = 'own/c23/target/abi.run.c'
REJECT = 'own/c23/one/invalid.reject.c'


def row(name, code):
    return {'name': name, 'code': code}


class C23Gate(unittest.TestCase):
    def test_exact_lane_in_any_order(self):
        expected = {RUN: 'PASS', KNOWN: 'FAIL', UNAVAILABLE: 'UNSUPPORTED', REJECT: 'PASS'}
        validate(expected, [row(REJECT, 'PASS'), row(UNAVAILABLE, 'UNSUPPORTED'),
                            row(KNOWN, 'FAIL'), row(RUN, 'PASS')])

    def test_missing_cases_including_known_failures_and_exclusions(self):
        for code in ('PASS', 'FAIL', 'UNSUPPORTED'):
            with self.subTest(code=code), self.assertRaises(ValueError):
                validate({RUN: code, REJECT: 'PASS'}, [row(REJECT, 'PASS')])
        with self.assertRaises(ValueError):
            validate({RUN: 'PASS'}, [])

    def test_unplanned_case_or_replacement_with_same_basename(self):
        for rows in ([row(RUN, 'PASS'), row(KNOWN, 'PASS')], [row(KNOWN, 'PASS')],
                     [row(RUN, 'PASS'), row(UNAVAILABLE, 'UNSUPPORTED')]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                validate({RUN: 'PASS'}, rows)

    def test_duplicate_even_when_first_or_last_copy_matches(self):
        for codes in (('PASS', 'PASS'), ('FAIL', 'PASS'), ('PASS', 'FAIL')):
            with self.subTest(codes=codes), self.assertRaises(ValueError):
                validate({RUN: 'PASS'}, [row(RUN, code) for code in codes])

    def test_regression_cannot_be_offset_by_an_improvement(self):
        with self.assertRaises(ValueError):
            validate({RUN: 'PASS', KNOWN: 'FAIL'}, [row(RUN, 'FAIL'), row(KNOWN, 'PASS')])

    def test_every_outcome_change_requires_an_explicit_rebaseline(self):
        for before in ('PASS', 'FAIL', 'UNSUPPORTED'):
            for after in ('PASS', 'FAIL', 'UNSUPPORTED'):
                if before == after:
                    continue
                with self.subTest(before=before, after=after):
                    with self.assertRaises(ValueError) as caught:
                        validate({KNOWN: before}, [row(KNOWN, after)])
                    self.assertIn(KNOWN, str(caught.exception))
                    validate({KNOWN: after}, [row(KNOWN, after)])

    def test_infrastructure_errors_and_other_codes_never_count_as_known_failures(self):
        for code in ('XPASS', 'XFAIL', 'UNRESOLVED', 'TIMEOUT', 'ERROR', 'SKIP', 'fail', ''):
            with self.subTest(code=code), self.assertRaises(ValueError):
                validate({KNOWN: 'FAIL'}, [row(KNOWN, code)])


if __name__ == '__main__':
    unittest.main()
