"""Checks for the c-testsuite adapter without a native C compiler."""

from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import signal
import sys
import tempfile
import time
import unittest
from unittest import mock

from . import c_testsuite, transcript
from .transcript import Run


ORIGIN = b'org=example.org\nrepository=fixture\nversion=1\npath=fixture.c\n'
OUTPUT = b'out\r\n\xfferr\nlast\n'


class StubCompiler:
    name = 'ycxx'
    standard = 'c23'
    version = 'test fixture'
    available = True
    why_missing = 'deliberately unavailable'

    program = ('import os\nos.write(1, b"out\\r\\n")\nos.write(2, b"\\xfferr\\n")\n'
               'os.write(1, b"last\\n")\n')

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
        program = self.program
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
        self.assertEqual(result['evidence_totals']['ycxx'], {'deferred': 1, 'unsupported': 1})
        self.assertEqual(compiler.calls, [])

    def test_exact_combined_output_and_original_source_path(self):
        self.add('00174')
        compiler = StubCompiler()
        result = self.run_cases(compiler)
        self.assertEqual(result['totals']['ycxx'], {'pass': 1})
        self.assertEqual(result['evidence_totals']['ycxx'], {'verified-output': 1})
        row = result['cases'][0]
        self.assertEqual(row['link_flags'], ('-lm',))
        self.assertEqual(row['compilers']['ycxx']['exit_status'], {'compile': 0, 'link': 0, 'run': 0})
        self.assertEqual(row['compilers']['ycxx']['evidence'], 'verified-output')
        self.assertEqual(compiler.calls[0], ('compile', self.root / row['path'], ('-fcompat=clang', '-c')))
        self.assertIn('-lm', row['compilers']['ycxx']['transcript'])
        self.assertEqual(self.run_cases(StubCompiler(), 'new-revision')['cases'][0]['link_flags'], ())

    def test_program_does_not_inherit_driver_environment(self):
        self.add('00002')
        compiler = StubCompiler()
        compiler.program += 'if "YCXX_TEST_DRIVER_MARKER" in os.environ: raise SystemExit(3)\n'
        with mock.patch.dict(os.environ, {'YCXX_TEST_DRIVER_MARKER': 'present'}):
            result = self.run_cases(compiler)
        self.assertEqual(result['evidence_totals']['ycxx'], {'verified-output': 1})

    def test_excess_output_records_only_one_byte_beyond_expected(self):
        expected = b'out\r\n'
        self.add('00002', output=expected)
        row = self.run_cases(StubCompiler())['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['evidence'], 'output-mismatch')
        self.assertIn(f'combined output: {OUTPUT[:len(expected) + 1]!r}', row['transcript'])
        self.assertNotIn(repr(OUTPUT), row['transcript'])

    def test_continuous_output_stops_before_timeout(self):
        self.add('00002', output=b'xxx')
        compiler = StubCompiler()
        # Pace the writer to keep even a broken runner from filling the disk.
        compiler.program = ('import os, time\n'
                            'while True:\n'
                            '    os.write(2, b"x" * 1024)\n'
                            '    time.sleep(0.01)\n')
        start = time.monotonic()
        result = c_testsuite.run(self.root, c_testsuite.BASELINE_REVISION, self.files, {'ycxx': compiler},
                                 emulator=(sys.executable,), timeout=5)
        self.assertLess(time.monotonic() - start, 4)
        row = result['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['verdict'], 'output-mismatch')
        self.assertEqual(row['evidence'], 'output-mismatch')
        self.assertEqual(row['exit_status']['run'], -signal.SIGKILL)
        self.assertIn("combined output: b'xxxx'", row['transcript'])
        self.assertNotIn('x' * 32, row['transcript'])

    def split_run(self, limit, stdout, stderr, *, raw_stdout_to=None, delay=0, timeout=5):
        program = (f'import os, time\nos.write(1, {stdout!r})\nos.write(2, {stderr!r})\n'
                   f'time.sleep({delay})\n')
        return transcript.Transcript(split_limit=limit).run(
            'compile', [sys.executable, '-c', program], cwd=self.root,
            timeout=timeout, raw_stdout_to=raw_stdout_to)

    def test_split_output_allows_each_stream_to_reach_the_limit(self):
        result = self.split_run(4, b'out!', b'err!')
        self.assertEqual(result.status, 0)
        self.assertEqual((result.stdout, result.stderr), ('out!', 'err!'))
        self.assertFalse(result.output_limit)
        self.assertFalse(result.lifecycle_error)

    def test_split_output_stops_on_either_stream(self):
        excess = b'x' * 64
        for stream, out, err in (('stdout', excess, b''), ('stderr', b'', excess)):
            with self.subTest(stream=stream):
                result = self.split_run(4, out, err, delay=4, timeout=2)
                self.assertTrue(result.output_limit)
                self.assertEqual(result.status, -signal.SIGKILL)
                self.assertIn(getattr(result, stream), ('xxxx', 'xxxxx'))

    def test_split_output_counts_bytes_before_decoding(self):
        result = self.split_run(3, b'', b'\xc3\xa9\xc3\xa9')
        self.assertTrue(result.output_limit)

    def test_split_raw_stdout_preserves_bytes_and_bounds_the_file(self):
        data = b'\xff\x00\r\n'
        exact = self.root / 'exact.out'
        result = self.split_run(4, data, b'warn', raw_stdout_to=exact)
        self.assertEqual(result.status, 0)
        self.assertFalse(result.output_limit)
        self.assertEqual((result.stdout, result.stderr), ('', 'warn'))
        self.assertEqual(exact.read_bytes(), data)

        excess = self.root / 'excess.out'
        result = self.split_run(4, data * 16, b'', raw_stdout_to=excess)
        self.assertTrue(result.output_limit)
        self.assertEqual(result.stdout, '')
        self.assertIn(excess.read_bytes(), (data, data + data[:1]))

    def test_split_timeout_is_not_an_output_limit(self):
        result = self.split_run(4, b'ok', b'', delay=4, timeout=1)
        self.assertIsNone(result.status)
        self.assertFalse(result.output_limit)
        self.assertFalse(result.lifecycle_error)

    def test_bounded_run_rejects_ignored_sigchld_before_spawn(self):
        with (mock.patch.object(signal, 'getsignal', return_value=signal.SIG_IGN) as disposition,
              mock.patch.object(transcript.subprocess, 'Popen', side_effect=AssertionError('unexpected spawn')) as spawn):
            with self.assertRaises(RuntimeError):
                transcript.Transcript().run('run', ['fixture'], combined_limit=0)
            disposition.assert_called_with(signal.SIGCHLD)
            spawn.assert_not_called()

    def test_lost_leader_is_unregistered_without_signalling_its_group(self):
        # Give the bounded reader real EOF without starting any processes.
        reader, writer = os.pipe()
        os.close(writer)
        with (os.fdopen(reader, 'rb') as stream,
              mock.patch.object(signal, 'getsignal', return_value=signal.SIG_DFL),
              mock.patch.object(transcript, '_live', set()) as live,
              mock.patch.object(transcript.subprocess, 'Popen') as spawn,
              mock.patch.object(transcript, '_killpg') as kill,
              mock.patch.object(transcript, '_wait_leader') as wait):
            proc = spawn.return_value
            proc.pid = 12345
            proc.stdout = stream
            proc.stderr = None  # combined_limit redirects stderr to stdout.

            def lost_leader(leader, deadline, timeout):
                self.assertIs(leader, proc)
                self.assertIn(proc.pid, live)
                raise ChildProcessError('leader already reaped')

            wait.side_effect = lost_leader
            with self.assertRaisesRegex(ChildProcessError, 'leader already reaped'):
                transcript.Transcript().run('run', ['fixture'], combined_limit=0)
            self.assertNotIn(proc.pid, live)
            kill.assert_not_called()

    def compiler_with_child(self, *, wait):
        self.add('00002')
        compiler = StubCompiler()
        # Close every inherited stream while staying in the leader's process group.
        # The test releases the marker only after the adapter has returned. Bound
        # both waits so a broken adapter cannot leave a permanent child behind.
        child = f"""
from pathlib import Path
import time
root = Path({str(self.root)!r})
(root / 'ready').touch()
for _ in range(500):
    if (root / 'release').exists():
        (root / 'survived').touch()
        break
    time.sleep(0.01)
"""
        compiler.program += f"""
from pathlib import Path
import subprocess, sys, time
subprocess.Popen([sys.executable, '-c', {child!r}], stdin=subprocess.DEVNULL,
                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
for _ in range(300):
    if Path({str(self.root / 'ready')!r}).exists():
        break
    time.sleep(0.01)
else:
    raise SystemExit(3)
time.sleep({4 if wait else 0})
"""
        return compiler

    def check_child_cleanup(self):
        self.assertTrue((self.root / 'ready').exists())
        (self.root / 'release').touch()
        time.sleep(0.3)
        self.assertFalse((self.root / 'survived').exists())

    def test_compiler_zero_exit_with_surviving_child_stops_before_link(self):
        compiler = self.compiler_with_child(wait=False)
        with mock.patch.object(compiler, 'build', return_value=[sys.executable, '-c', compiler.program]):
            result = self.run_cases(compiler)
        self.check_child_cleanup()
        row = result['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['exit_status'], {'compile': 0})
        self.assertEqual(row['verdict'], 'lifecycle-error')
        self.assertEqual(row['evidence'], 'lifecycle-error')

    def test_split_failure_flags_override_successful_compiler_exits(self):
        self.add('00002')
        for phase in ('compile', 'link'):
            for flag, verdict in (('output_limit', 'output-limit'), ('lifecycle_error', 'lifecycle-error')):
                stages = [Run(0, '', '', 0)] if phase == 'link' else []
                stages.append(Run(0, '', '', 0, **{flag: True}))
                with self.subTest(phase=phase, flag=flag):
                    with mock.patch.object(c_testsuite.Transcript, 'run', side_effect=stages):
                        result = self.run_cases(StubCompiler())
                    row = result['cases'][0]['compilers']['ycxx']
                    self.assertEqual(row['verdict'], verdict)
                    self.assertEqual(row['evidence'], verdict)
                    statuses = {'compile': 0, 'link': 0} if phase == 'link' else {'compile': 0}
                    self.assertEqual(row['exit_status'], statuses)

    def test_exact_output_with_surviving_child_is_not_verified(self):
        result = self.run_cases(self.compiler_with_child(wait=False))
        self.check_child_cleanup()
        row = result['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['exit_status'], {'compile': 0, 'link': 0, 'run': 0})
        self.assertIs(row['output_matches'], True)
        self.assertEqual(row['verdict'], 'lifecycle-error')
        self.assertEqual(row['evidence'], 'lifecycle-error')
        self.assertEqual(result['evidence_totals']['ycxx'], {'lifecycle-error': 1})

    def test_timeout_cleans_up_child_with_disconnected_streams(self):
        compiler = self.compiler_with_child(wait=True)
        result = c_testsuite.run(self.root, c_testsuite.BASELINE_REVISION, self.files, {'ycxx': compiler},
                                 emulator=(sys.executable,), timeout=1)
        self.check_child_cleanup()
        row = result['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['verdict'], 'timeout')
        self.assertIsNone(row['exit_status']['run'])

    def test_cancellation_cleans_up_child_with_disconnected_streams(self):
        compiler = self.compiler_with_child(wait=True)
        # Exercise the driver's cancellation entry point without installing
        # signal handlers or leaving the test process in the stopping state.
        with mock.patch.object(transcript, '_stopping', False), mock.patch.object(transcript, '_live', set()):
            with ThreadPoolExecutor(max_workers=1) as executor:
                pending = executor.submit(self.run_cases, compiler)
                deadline = time.monotonic() + 3
                while not (self.root / 'ready').exists() and time.monotonic() < deadline and not pending.done():
                    time.sleep(0.01)
                self.assertTrue((self.root / 'ready').exists())
                transcript.kill_all()
                result = pending.result()
            self.assertFalse(transcript._live)
        self.check_child_cleanup()
        row = result['cases'][0]['compilers']['ycxx']
        self.assertEqual(row['exit_status']['run'], -signal.SIGKILL)
        self.assertNotEqual(row['evidence'], 'verified-output')

    def test_phase_failures_do_not_count_as_passes(self):
        self.add('00170', output=b'different bytes')
        for phase, statuses in [('compile', {'compile': 1}), ('link', {'compile': 0, 'link': 1}),
                                ('run', {'compile': 0, 'link': 0, 'run': 2})]:
            with self.subTest(phase=phase):
                row = self.run_cases(StubCompiler(fail=phase))['cases'][0]
                self.assertTrue(row['strict_reference_rejection'])
                self.assertEqual(row['compilers']['ycxx']['verdict'], f'{phase}-fail')
                self.assertEqual(row['compilers']['ycxx']['evidence'], f'{phase}-fail')
                self.assertEqual(row['compilers']['ycxx']['exit_status'], statuses)
        row = self.run_cases(StubCompiler())['cases'][0]
        self.assertEqual(row['compilers']['ycxx']['verdict'], 'output-mismatch')
        self.assertEqual(row['compilers']['ycxx']['evidence'], 'output-mismatch')

    def test_output_evidence_requires_byte_equality_and_a_zero_exit(self):
        self.add('00002')
        self.add('00003', output=OUTPUT.replace(b'\r\n', b'\n'))
        result = self.run_cases(StubCompiler())
        self.assertEqual(result['evidence_totals']['ycxx'], {'verified-output': 1, 'output-mismatch': 1})
        failed = self.run_cases(StubCompiler(fail='run'))
        self.assertEqual(failed['evidence_totals']['ycxx'], {'run-fail': 1, 'output-mismatch': 1})
        exact, excess = (row['compilers']['ycxx'] for row in failed['cases'])
        self.assertEqual(exact['verdict'], 'run-fail')
        self.assertEqual(exact['exit_status']['run'], 2)
        self.assertEqual(excess['verdict'], 'output-mismatch')
        # A short-lived writer can finish before the runner kills its process group.
        self.assertIn(excess['exit_status']['run'], (2, -signal.SIGKILL))

    def test_compile_guard_and_process_failures_have_no_verified_evidence(self):
        self.add('00002')
        compiler = StubCompiler()
        controls = (
            (Run(1, '', 'fixture.c:1:1: error: unsupported C declarator', 0), 'compile-fail'),
            (Run(1, '', 'ycxx: error: C23 preprocessing is unavailable', 0), 'compile-fail'),
            (Run(127, '', '', 0), 'process-error'),
            (Run(None, '', '', 0), 'timeout'),
        )
        for observed, verdict in controls:
            with self.subTest(verdict=verdict), mock.patch.object(c_testsuite.Transcript, 'run', return_value=observed):
                result = self.run_cases(compiler)
                self.assertEqual(result['totals']['ycxx'], {verdict: 1})
                self.assertEqual(result['evidence_totals']['ycxx'], {verdict: 1})
                row = result['cases'][0]['compilers']['ycxx']
                self.assertEqual(row['exit_status'], {'compile': observed.status})

        compiler.available = False
        with mock.patch.object(c_testsuite.Transcript, 'run', side_effect=AssertionError('compiler was called')):
            result = self.run_cases(compiler)
        self.assertEqual(result['evidence_totals']['ycxx'], {'compiler-unavailable': 1})

    def test_unlocated_process_error_keeps_the_raw_failed_stage(self):
        self.add('00002')
        controls = (
            ('ycxx', 'compile', "ycxx: error: unsupported option '-std=c23'"),
            ('gcc', 'compile', "cc1: error: unrecognized command-line option '-std=c23'"),
            ('clang', 'link', "clang: error: unknown argument: '-unsupported-link-option'"),
            ('clang', 'link', "ld.lld: error: unknown argument: '--unsupported-link-option'"),
            ('gcc', 'link', "gcc: fatal error: cannot execute 'ld': No such file or directory"),
            ('gcc', 'link', "collect2: fatal error: cannot find 'ld'"),
            ('gcc', 'compile', 'fixture.c:1:1: internal compiler error: assertion'),
        )
        for name, phase, diagnostic in controls:
            compiler = StubCompiler()
            compiler.name = name
            for failure in (Run(1, '', diagnostic, 0), Run(1, diagnostic, '', 0)):
                stages = [Run(0, '', '', 0)] if phase == 'link' else []
                stages.append(failure)
                with self.subTest(phase=phase, compiler=name, stdout=failure.stdout):
                    with mock.patch.object(c_testsuite.Transcript, 'run', side_effect=stages):
                        result = self.run_cases(compiler)
                    self.assertEqual(result['totals']['ycxx'], {f'{phase}-fail': 1})
                    self.assertEqual(result['evidence_totals']['ycxx'], {'process-error': 1})
                    row = result['cases'][0]['compilers']['ycxx']
                    statuses = {'compile': 0, 'link': 1} if phase == 'link' else {'compile': 1}
                    self.assertEqual(row['exit_status'], statuses)

    def test_linker_diagnostics_keep_link_failure_evidence(self):
        self.add('00002')
        controls = (
            ('gcc', "/usr/bin/ld: case.o: undefined reference to `missing'\n"
                    'collect2: error: ld returned 1 exit status'),
            ('clang', 'ld.lld: error: undefined symbol: missing\n'
                      'clang: error: linker command failed with exit code 1 (use -v to see invocation)'),
            ('clang', 'ld.lld: error: invalid linker script: case.ld'),
        )
        for name, stderr in controls:
            compiler = StubCompiler()
            compiler.name = name
            stages = [Run(0, '', '', 0), Run(1, '', stderr, 0)]
            with self.subTest(compiler=name):
                with mock.patch.object(c_testsuite.Transcript, 'run', side_effect=stages):
                    result = self.run_cases(compiler)
                self.assertEqual(result['totals']['ycxx'], {'link-fail': 1})
                self.assertEqual(result['evidence_totals']['ycxx'], {'link-fail': 1})


if __name__ == '__main__':
    unittest.main()
