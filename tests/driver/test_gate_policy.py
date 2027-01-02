"""Independent C23 baseline and Linux CI contract controls (#3429, #4939)."""

from pathlib import Path
import re
import unittest

from tests.driver.c23_gate import protect


RUN = 'own/c23/one/check.run.c'
OTHER = 'own/c23/two/check.run.c'
DIAGNOSTIC = 'expected diagnostic at 4:12 was missing'
PROFILES = ('spec', 'gcc', 'clang')


class GatePolicy(unittest.TestCase):
    def test_existing_status_and_new_passing_case(self):
        base = {RUN: ('*', ''), OTHER: ('clang', DIAGNOSTIC)}
        protect(base, dict(base))
        protect(base, {**base, 'own/c23/new.accept.c': ('gcc', '')})

    def test_improvement_and_eligibility_expansion(self):
        for profile in PROFILES:
            with self.subTest(profile=profile):
                protect({RUN: (profile, DIAGNOSTIC)}, {RUN: (profile, '')})
                protect({RUN: (profile, '')}, {RUN: ('*', '')})

    def test_no_case_can_be_dropped_or_replaced_by_basename(self):
        for failure in ('', DIAGNOSTIC):
            for candidate in ({}, {OTHER: ('*', failure)}):
                with self.subTest(failure=failure, candidate=candidate), self.assertRaises(ValueError):
                    protect({RUN: ('*', failure)}, candidate)

    def test_narrowing_or_switching_profiles_loses_eligibility(self):
        for after in PROFILES:
            for before in ('*', *PROFILES):
                if before == after:
                    continue
                with self.subTest(before=before, after=after), self.assertRaises(ValueError):
                    protect({RUN: (before, '')}, {RUN: (after, '')})

    def test_new_failures_cannot_be_baselined(self):
        with self.assertRaises(ValueError):
            protect({RUN: ('*', '')}, {RUN: ('*', ''), OTHER: ('spec', DIAGNOSTIC)})
        with self.assertRaises(ValueError):
            protect({RUN: ('gcc', '')}, {RUN: ('gcc', DIAGNOSTIC)})

    def test_same_failure_count_cannot_mask_a_regression(self):
        with self.assertRaises(ValueError):
            protect({RUN: ('*', ''), OTHER: ('*', DIAGNOSTIC)},
                    {RUN: ('*', DIAGNOSTIC), OTHER: ('*', '')})


class WorkflowContract(unittest.TestCase):
    def job(self, name):
        path = Path(__file__).resolve().parents[2] / '.github/workflows/ci.yml'
        # Limit matches to the named job. Other jobs have different time
        # budgets and optional steps, and some also run tools/test.
        jobs = path.read_text(encoding='utf-8').split('\njobs:\n', 1)[-1]
        block = re.search(rf'^  {re.escape(name)}:[ \t]*\n(.*?)(?=^  [^#\s]|^[^#\s]|\Z)',
                          jobs, re.MULTILINE | re.DOTALL)
        self.assertIsNotNone(block, name)
        return block.group(1)

    def test_c23_gate_is_required(self):
        gate = self.job('c23-gate')
        self.assertNotRegex(gate, r'(?m)^ +(?:- )?continue-on-error:')
        self.assertRegex(gate, r'(?m)^ +(?:(?:- )?run: +)?python3 -B -m tests\.driver\.c23_gate'
                               r'(?: +[^\n|;&]*)?$')

    def test_linux_budget_preserves_both_driver_tiers(self):
        linux = self.job('test')
        timeout = re.search(r'^    timeout-minutes: +(\d+)\b', linux, re.MULTILINE)
        self.assertIsNotNone(timeout)
        self.assertGreater(int(timeout.group(1)), 30)
        self.assertRegex(linux, r'(?m)^ +tools/test -x policy failed affected core --base\b')
        self.assertRegex(linux, r'(?m)^ +tools/test -x failed affected core wider rest\b')


if __name__ == '__main__':
    unittest.main()
