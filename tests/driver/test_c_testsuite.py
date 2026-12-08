"""Checks for the c-testsuite adapter without a native C compiler."""

import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

from . import c_testsuite


ORIGIN = b'org=example.org\nrepository=fixture\nversion=1\npath=fixture.c\n'
OUTPUT = b'out\r\n\xfferr\nlast\n'


class StubCompiler:
    name = 'ycxx'
    standard = 'c23'
    version = 'test fixture'
    available = True
    why_missing = 'deliberately unavailable'

    def __init__(self, fail=None, reason=''):
        self.fail = fail
        self.reason = reason
        self.calls = []

    def lacks(self, feature):
        return self.reason

    def build(self, source, output, flags):
        phase = 'compile' if '-c' in flags else 'link'
        self.calls.append((phase, source, flags))
        if self.fail == phase:
            return [sys.executable, '-c', 'raise SystemExit(1)']
        program = ('import os\nos.write(1, b"out\\r\\n")\nos.write(2, b"\\xfferr\\n")\n'
                   'os.write(1, b"last\\n")\n')
        if self.fail == 'run':
            program += 'raise SystemExit(2)\n'
        return [sys.executable, '-c', 'from pathlib import Path; import sys; '
                'Path(sys.argv[1]).write_text(sys.argv[2])', output, program]


class CTestsuite(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.files = {}

    def add(self, case, *, origin=ORIGIN, output=OUTPUT):
        source = f'tests/single-exec/{case}.c'
        inputs = {source: b'int main(void) { return 0; }\n', f'{source}.tags': b'portable c11\n'}
        if origin is not None:
            inputs[f'{source}.otags'] = origin
        if output is not None:
            inputs[f'{source}.expected'] = output
        for name, data in inputs.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            self.files[name] = hashlib.sha256(data).hexdigest()

    def run_cases(self, compiler, revision=c_testsuite.BASELINE_REVISION):
        return c_testsuite.run(self.root, revision, self.files, {'ycxx': compiler}, emulator=(sys.executable,),
                               compatibility='clang')

    def test_unavailable_and_deferred_cases_have_no_processes(self):
        self.add('00001', origin=None)
        self.add('00002')
        compiler = StubCompiler(reason='native C is unavailable')
        with mock.patch.object(c_testsuite.tempfile, 'TemporaryDirectory',
                               side_effect=AssertionError('staging directory was made')):
            result = self.run_cases(compiler)
        self.assertEqual(result['case_count'], 2)
        self.assertEqual(result['totals']['ycxx'], {'deferred': 1, 'unsupported': 1})
        self.assertEqual(compiler.calls, [])

    def test_exact_combined_output_and_original_source_path(self):
        self.add('00174')
        compiler = StubCompiler()
        result = self.run_cases(compiler)
        self.assertEqual(result['totals']['ycxx'], {'pass': 1})
        row = result['cases'][0]
        self.assertEqual(row['link_flags'], ('-lm',))
        self.assertEqual(row['compilers']['ycxx']['exit_status'], {'compile': 0, 'link': 0, 'run': 0})
        self.assertEqual(compiler.calls[0], ('compile', self.root / row['path'], ('-fcompat=clang', '-c')))
        self.assertIn('-lm', row['compilers']['ycxx']['transcript'])
        self.assertEqual(self.run_cases(StubCompiler(), 'new-revision')['cases'][0]['link_flags'], ())

    def test_phase_failures_do_not_count_as_passes(self):
        self.add('00170', output=b'different bytes')
        for phase, statuses in [('compile', {'compile': 1}), ('link', {'compile': 0, 'link': 1}),
                                ('run', {'compile': 0, 'link': 0, 'run': 2})]:
            with self.subTest(phase=phase):
                row = self.run_cases(StubCompiler(fail=phase))['cases'][0]
                self.assertTrue(row['strict_reference_rejection'])
                self.assertEqual(row['compilers']['ycxx']['verdict'], f'{phase}-fail')
                self.assertEqual(row['compilers']['ycxx']['exit_status'], statuses)
        row = self.run_cases(StubCompiler())['cases'][0]
        self.assertEqual(row['compilers']['ycxx']['verdict'], 'output-mismatch')


if __name__ == '__main__':
    unittest.main()
