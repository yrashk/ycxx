"""Focused checks for Clang's literal C23 preprocessing recipes."""

import hashlib
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

from . import clang_c23_oracles as oracle
from . import transcript
from .transcript import Run, Transcript


def captured(raw_stdout_to, payload, **flags):
    digest = None
    if raw_stdout_to is not None:
        raw_stdout_to.write_bytes(payload)
        digest = hashlib.sha256(raw_stdout_to.read_bytes()).hexdigest()
    return Run(0, '', '', 0, snapshot_sha256=digest, **flags)


class ClangC23Oracle(unittest.TestCase):
    def test_preserves_direct_verify_and_filecheck_options(self):
        verify = oracle.classify('%clang_cc1 %s -Eonly -std=c23 -verify=undef-true')
        self.assertEqual(verify.compiler, ('%s', '-Eonly', '-std=c23', '-verify=undef-true'))
        self.assertFalse(verify.deferred)
        check = oracle.classify('%clang_cc1 -std=c23 %s -E -dE --embed-dir=%S/Inputs '
                                '| FileCheck %s --check-prefix DIRECTIVE')
        self.assertEqual(check.compiler, ('-std=c23', '%s', '-E', '-dE', '--embed-dir=%S/Inputs'))
        self.assertEqual(check.filecheck, ('%s', '--check-prefix', 'DIRECTIVE'))
        macro_check = oracle.classify('%clang_cc1 -std=c23 -triple=x86_64-pc-win32 -E -dM < /dev/null '
                                      '| FileCheck -match-full-lines -check-prefix C23-FMT %s')
        self.assertTrue(macro_check.empty_input)
        self.assertEqual(macro_check.compiler[-1], '/dev/null')
        self.assertEqual(macro_check.filecheck, ('-match-full-lines', '-check-prefix', 'C23-FMT', '%s'))

    def test_placeholder_must_not_be_consumed_by_an_option(self):
        for command in ('%clang_cc1 -std=c23 -E -o %s - | FileCheck %s',
                        '%clang_cc1 -std=c23 %s -E | FileCheck --check-prefix %s EXPANDED'):
            with self.subTest(command=command):
                self.assertTrue(oracle.classify(command).deferred)

    def test_only_literal_argv_and_controlled_input_are_admitted(self):
        for command in (
            '%clang_cc1 -std=c23 -E %s ; printf hacked',
            '%clang_cc1 -std=c23 -E %s -o %t | FileCheck %s',
            '%clang_cc1 -std=c23 -E %s -o /tmp/unexpected | FileCheck %s',
            '%clang_cc1 -std=c23 -E %s @/tmp/flags -verify',
            '%clang_cc1 -std=c23 -E %s --embed-dir=%S/../../.. -verify',
            '%clang_cc1 -std=c23 -E %s -include %S/config.h -verify',
            '%clang_cc1 -std=c23 -E -dM < /tmp/input | FileCheck %s',
            '%clang_cc1 -std=c23 -E -dM /dev/null < /dev/null | FileCheck %s',
            '%clang_cc1 -std=c23 -E -dM -verify < /dev/null',
            '%clang_cc1 -std=c23 -E %s | FileCheck %s --input-file=/tmp/input',
            '%clang_cc1 -std=c23 -E %s | FileCheck %s --check-prefix EXPANDED | cat',
            '%clang_cc1 -std=c23 -E %s -verify 2>&1',
            'not %clang_cc1 -std=c23 -E %s -verify',
        ):
            with self.subTest(command=command):
                self.assertTrue(oracle.classify(command).deferred)
        self.assertEqual(oracle.classify('%clang_cc1 -std=c23 -E -verify %s', ('REQUIRES: a-target',)).deferred,
                         'unhandled-lit-conditions')

    def test_continuation_is_one_run_and_unrelated_profiles_stay_visible(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / oracle.DIRECTORY / 'c23-example.c'
            source.parent.mkdir(parents=True)
            content = (b'// RUN: %clang_cc1 -std=c11 -E %s | FileCheck %s\n'
                       b'// RUN: %clang_cc1 -std=c23 -E %s \\\n'
                       b'// RUN:     | FileCheck %s\n'
                       b'// RUN: %clang_cc1 -std=c23 -fsyntax-only -verify %s\n'
                       b'// RUN: %clang_cc1 -std=c23 -E %s \\\n')
            source.write_bytes(content)
            files = {str(source.relative_to(root)): hashlib.sha256(content).hexdigest()}
            with mock.patch.object(Transcript, 'run', side_effect=AssertionError('missing tool was called')):
                result = oracle.run(root, 'pinned-revision', files, clang=None)
            self.assertEqual(result['source_count'], 1)
            self.assertEqual(result['run_count'], 3)
            self.assertEqual(result['other_profile_runs'], 1)
            self.assertEqual(result['reference_totals'], {'tool-unavailable': 1, 'deferred': 2})
            self.assertEqual(result['deferrals'], {'non-preprocess-action': 1, 'unterminated-run-continuation': 1})
            self.assertEqual(result['ycxx_totals'], {'unsupported': 1, 'deferred': 2})
            self.assertEqual(result['evidence_totals']['ycxx'], result['ycxx_totals'])
            self.assertEqual(result['runs'][0]['line'], 2)

    def test_verified_source_change_prevents_any_invocation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            relative = oracle.DIRECTORY / 'changed.c'
            source = root / relative
            source.parent.mkdir(parents=True)
            original = b'// RUN: %clang_cc1 -std=c23 -E %s -verify\n'
            source.write_bytes(original + b'changed')
            files = {str(relative): hashlib.sha256(original).hexdigest()}
            with mock.patch.object(Transcript, 'run', side_effect=AssertionError('changed file was compiled')):
                with self.assertRaisesRegex(ValueError, 'differs from authenticated inventory'):
                    oracle.run(root, 'pinned-revision', files, clang='/pinned/clang')

    def test_unsupported_verification_never_invokes_either_compiler(self):
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        marker = '// expected-no-diagnostics\n'
        controls = (
            ('-verify', 'int fixture;\n'),
            ('-verify', '// expected-error {{message}}\n'),
            ('-verify', 'const char *s = "expected-no-diagnostics";\n'),
            ('-verify', marker + marker),
            ('-verify', marker + '// expected-warning {{message}}\n'),
            ('-verify', marker.rstrip() + ' trailing text\n'),
            ('-verify=custom', marker),
            ('-verify=expected,custom', marker),
        )
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'fixture.c'
            for flag, content in controls:
                recipe = oracle.classify(f'%clang_cc1 -std=c23 -E %s {flag}')
                source.write_text(content)
                with self.subTest(flag=flag, content=content), mock.patch.object(Transcript, 'run') as execute:
                    reference = oracle.observe(recipe, source, '/pinned/clang', None, 60)
                    self.assertEqual(reference['verdict'], 'unsupported')
                    result = oracle.observe_ycxx(recipe, source, native, None, 60, 'spec', reference_passed=True)
                    self.assertEqual(result['verdict'], 'unsupported')
                    execute.assert_not_called()

    def test_only_a_leading_unspliced_no_diagnostics_marker_is_actionable(self):
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        recipe = '// RUN: %clang_cc1 -std=c23 -E %s -verify\n'
        marker = '// expected-no-diagnostics\n'
        controls = (
            ('\n  // comment\n\t\n' + marker + 'int example;\n', 'pass'),
            ('#if 0\n' + marker + '#endif\n', 'unsupported'),
            ('/*\n' + marker + '*/\n', 'unsupported'),
            ('// continued \\\n' + marker, 'unsupported'),
            ('int example;\n' + marker, 'unsupported'),
        )
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            relative = oracle.DIRECTORY / 'fixture.c'
            source = root / relative
            source.parent.mkdir(parents=True)
            for content, verdict in controls:
                source.write_text(recipe + content)
                files = {str(relative): hashlib.sha256(source.read_bytes()).hexdigest()}
                success = Run(0, '', '', 0)
                with self.subTest(content=content), mock.patch.object(Transcript, 'run', return_value=success) as execute:
                    report = oracle.run(root, 'revision', files, clang='/pinned/clang', ycxx=native)
                    self.assertEqual(report['reference_totals'], {verdict: 1})
                    self.assertEqual(report['ycxx_totals'], {verdict: 1})
                    self.assertEqual(execute.call_count, 2 if verdict == 'pass' else 0)

    def test_filecheck_and_hash_use_raw_preprocessor_bytes(self):
        recipe = oracle.classify('%clang_cc1 -std=c23 -E %s | FileCheck %s')
        payload = b'first\r\n\xffsecond\r\n'
        producer = [sys.executable, '-c', f'import os; os.write(1, {payload!r})']
        with tempfile.TemporaryDirectory() as directory:
            # Use Python as FileCheck, with the source argument as the checker script.
            checker = Path(directory) / 'check.py'
            checker.write_text('from pathlib import Path\nimport sys\n'
                               'data = Path(sys.argv[1].removeprefix("--input-file=")).read_bytes()\n'
                               f'raise SystemExit(data != {payload!r})\n')
            result = oracle.observe_command(recipe, checker, producer, sys.executable, 60)
        self.assertEqual(result['verdict'], 'pass')
        self.assertEqual(result['preprocessed_sha256'], hashlib.sha256(payload).hexdigest())

    def test_filecheck_observes_only_successful_preprocessing(self):
        recipe = oracle.classify('%clang_cc1 -std=c23 -E %s | FileCheck %s --check-prefix C23')
        source = Path('/verified/test.c')
        with mock.patch.object(Transcript, 'run', return_value=Run(1, '', 'preprocess error', 0)) as execute:
            answer = oracle.observe(recipe, source, '/pinned/clang', '/pinned/FileCheck', 60)
        self.assertEqual(answer['verdict'], 'process-error')
        execute.assert_called_once()

        def stage(step, command, *, cwd, timeout, raw_stdout_to=None):
            if step == 'preprocess':
                self.assertEqual(raw_stdout_to, cwd / 'preprocess.out')
                return captured(raw_stdout_to, b'int check;\n')
            self.assertEqual(command, ['/pinned/FileCheck', str(source), '--check-prefix', 'C23',
                                       f'--input-file={cwd / "preprocess.out"}'])
            return Run(1, '', 'check failed', 0)

        with mock.patch.object(Transcript, 'run', side_effect=stage) as execute:
            answer = oracle.observe(recipe, source, '/pinned/clang', '/pinned/FileCheck', 60)
        self.assertEqual(answer['verdict'], 'mismatch')
        self.assertEqual(answer['preprocessed_sha256'], hashlib.sha256(b'int check;\n').hexdigest())
        self.assertEqual(execute.call_count, 2)

    def check_failed_snapshot(self, root):
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        relative = oracle.DIRECTORY / 'tokens.c'
        source = root / relative
        source.parent.mkdir(parents=True)
        command = '%clang_cc1 -std=c23 -E %s | FileCheck %s'
        source.write_text(f'// RUN: {command}\n// CHECK: int fixture;\nint fixture;\n')
        files = {str(relative): hashlib.sha256(source.read_bytes()).hexdigest()}
        report = oracle.run(root, 'revision', files, clang='/pinned/clang', filecheck='/pinned/FileCheck', ycxx=native)
        self.assertEqual(report['run_count'], 1)
        row, = report['runs']
        self.assertEqual((row['path'], row['line'], row['upstream_run']), (str(relative), 1, command))
        for name in ('reference', 'ycxx'):
            self.assertEqual(row[name]['preprocess_exit'], 0)
            self.assertEqual(row[name]['verdict'], 'process-error')
            self.assertNotIn('filecheck_exit', row[name])
            self.assertNotIn('preprocessed_sha256', row[name])
        self.assertEqual(row['ycxx']['evidence'], 'process-error')
        self.assertEqual(report['evidence_totals']['ycxx'], {'process-error': 1})

    def test_producer_created_snapshot_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sentinel = root / 'sentinel'
            sentinel.write_bytes(b'producer bytes')

            def producer(args, *, cwd, **kwargs):
                self.assertNotEqual(args[0], '/pinned/FileCheck')
                # Keep the same regular file observable after the adapter removes its work directory.
                (cwd / 'preprocess.out').hardlink_to(sentinel)
                return SimpleNamespace(args=args, pid=mock.sentinel.pid, returncode=0)

            with mock.patch.object(transcript, '_live', set()), \
                    mock.patch.object(transcript.subprocess, 'Popen', side_effect=producer) as launch, \
                    mock.patch.object(transcript, '_bounded_output', return_value=(b'int fixture;\n', b'', False)):
                self.check_failed_snapshot(root)
                self.assertEqual(launch.call_count, 2)
            self.assertEqual(sentinel.read_bytes(), b'producer bytes')

    def test_missing_or_changed_snapshot_prevents_filecheck(self):
        for replacement in (None, b'int changed;\n'):
            def stage(step, command, *, cwd, timeout, raw_stdout_to=None):
                self.assertEqual(step, 'preprocess')
                self.assertEqual(raw_stdout_to, cwd / 'preprocess.out')
                if replacement is not None:
                    raw_stdout_to.write_bytes(replacement)
                return Run(0, '', '', 0, snapshot_sha256=hashlib.sha256(b'int fixture;\n').hexdigest())

            with self.subTest(replacement=replacement), tempfile.TemporaryDirectory() as directory, \
                    mock.patch.object(Transcript, 'run', side_effect=stage) as execute:
                self.check_failed_snapshot(Path(directory))
                self.assertEqual(execute.call_count, 2)

    def test_capture_failure_overrides_zero_exit_in_either_phase(self):
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'fixture.c'
            source.write_text('// expected-no-diagnostics\nint fixture;\n')
            for suffix, failed in (('-verify', 'preprocess'), ('| FileCheck %s', 'preprocess'),
                                   ('| FileCheck %s', 'FileCheck')):
                recipe = oracle.classify(f'%clang_cc1 -std=c23 -E %s {suffix}')
                for flag, verdict in (('output_limit', 'output-limit'), ('lifecycle_error', 'lifecycle-error')):
                    def stage(step, command, *, cwd, timeout, raw_stdout_to=None):
                        # Even a plausible raw prefix and a clean exit cannot
                        # authorize FileCheck once capture has failed.
                        return captured(raw_stdout_to, b'int fixture;\n', **{flag: step == failed})

                    for compiler in ('clang', 'ycxx'):
                        with self.subTest(recipe=suffix, failed=failed, flag=flag, compiler=compiler), \
                                mock.patch.object(oracle, 'Transcript', autospec=True) as capture:
                            execute = capture.return_value.run
                            execute.side_effect = stage
                            if compiler == 'clang':
                                result = oracle.observe(recipe, source, '/pinned/clang', '/pinned/FileCheck', 60)
                            else:
                                result = oracle.observe_ycxx(recipe, source, native, '/pinned/FileCheck', 60,
                                                             'spec', reference_passed=True)
                                self.assertEqual(result['evidence'], verdict)
                            self.assertEqual(result['verdict'], verdict)
                            capture.assert_called_once()
                            self.assertGreater(capture.call_args.kwargs['split_limit'], 0)
                            expected = ['preprocess'] if failed == 'preprocess' else ['preprocess', 'FileCheck']
                            self.assertEqual([call.args[0] for call in execute.call_args_list], expected)
                            self.assertEqual(result['preprocess_exit'], 0)
                            if failed == 'FileCheck':
                                self.assertEqual(result['filecheck_exit'], 0)
                            else:
                                self.assertNotIn('filecheck_exit', result)

    def test_native_filecheck_preserves_options_and_failed_invocation(self):
        recipe = oracle.classify('%clang_cc1 -std=c2x %s -E -P -o - | FileCheck %s')
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        source = Path('/verified/tokens.c')
        with mock.patch.object(Transcript, 'run', return_value=Run(1, '', 'ycxx: error: unsupported option', 0)) as run:
            result = oracle.observe_ycxx(recipe, source, native, '/pinned/FileCheck', 60, 'clang',
                                         reference_passed=True)
        self.assertEqual(result['verdict'], 'process-error')
        run.assert_called_once()
        self.assertEqual(run.call_args.args[1], ['/native/ycxx', '-fcompat=clang', '-std=c2x', str(source),
                                                '-E', '-P', '-o', '-'])

    def test_no_diagnostics_requires_success_and_empty_stderr_without_verify(self):
        recipe = oracle.classify('%clang_cc1 -std=c23 %s -E -verify')
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'fixture.c'
            source.write_text('// expected-no-diagnostics\nint fixture;\n')
            for result, verdict in ((Run(0, 'int fixture;\n', '', 0), 'pass'),
                                    (Run(0, '', 'unexpected warning', 0), 'mismatch'),
                                    (Run(0, '', ' \n', 0), 'mismatch'),
                                    (Run(1, '', f'{source}:2:1: error: located', 0), 'mismatch'),
                                    (Run(1, '', 'error: unsupported option', 0), 'process-error'),
                                    (Run(1, '', '', 0), 'process-error'),
                                    (Run(None, '', '', 0), 'timeout')):
                with self.subTest(result=result), mock.patch.object(Transcript, 'run', return_value=result) as run:
                    reference = oracle.observe(recipe, source, '/pinned/clang', None, 60)
                    self.assertEqual(reference['verdict'], verdict)
                    self.assertEqual(run.call_args.args[1], ['/pinned/clang', '-cc1', '-std=c23', str(source), '-E'])
                    answer = oracle.observe_ycxx(recipe, source, native, None, 60, 'spec', reference_passed=True)
                    self.assertEqual(answer['verdict'], verdict)
                    self.assertEqual(run.call_args.args[1],
                                     ['/native/ycxx', '-fcompat=spec', '-std=c23', str(source), '-E'])
                    self.assertEqual(run.call_count, 2)
            with mock.patch.object(Transcript, 'run', side_effect=AssertionError('unverified expectation ran')):
                result = oracle.observe_ycxx(recipe, source, native, None, 60, 'spec', reference_passed=False)
                self.assertEqual(result, {'verdict': 'unsupported',
                                          'reason': 'reference did not verify the no-diagnostics assertion'})

    def test_native_evidence_requires_accepted_input_or_matched_output(self):
        native = SimpleNamespace(available=True, standard='c23', exe='/native/ycxx', target_flags=[],
                                 lacks=lambda feature: None)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            folder = root / oracle.DIRECTORY
            folder.mkdir(parents=True)
            verify = '// RUN: %clang_cc1 -std=c23 -E %s -verify\n'
            fixtures = {
                'valid.c': verify + '// expected-no-diagnostics\n#if 1\nint sample;\n#endif\n',
                'invalid.c': verify + '#if ) // expected-error {{invalid token}}\nint sample;\n#endif\n',
                'tokens.c': '// RUN: %clang_cc1 -std=c23 -E %s | FileCheck %s\n// CHECK: int sample;\n'
                            'int sample;\n',
            }
            files = {}
            for name, source in fixtures.items():
                path = folder / name
                path.write_text(source)
                files[str(path.relative_to(root))] = hashlib.sha256(path.read_bytes()).hexdigest()

            for outcome in ('accepted', 'guard', 'driver-error'):
                def stage(step, command, *, cwd, timeout, raw_stdout_to=None):
                    if step == 'FileCheck':
                        return Run(0, '', '', 0)
                    self.assertNotIn(str(folder / 'invalid.c'), command)
                    self.assertNotIn('-verify', command)
                    if command[0] == native.exe:
                        if outcome != 'accepted':
                            if raw_stdout_to:
                                raw_stdout_to.write_bytes(b'')
                            stderr = f'{folder / "valid.c"}:3:5: error: unsupported C directive'
                            if outcome == 'driver-error':
                                stderr = 'ycxx: error: unsupported option\n' + stderr
                            return Run(1, '', stderr, 0)
                    return captured(raw_stdout_to, b'int sample;\n')

                with self.subTest(outcome=outcome), mock.patch.object(Transcript, 'run', side_effect=stage):
                    report = oracle.run(root, 'pinned-revision', files, clang='/pinned/clang',
                                        filecheck='/pinned/FileCheck', ycxx=native)
                    raw = ({'pass': 2, 'unsupported': 1} if outcome == 'accepted'
                           else {'mismatch': 1, 'process-error': 1, 'unsupported': 1})
                    evidence = {
                        'accepted': {'verified-acceptance': 1, 'verified-output': 1, 'unsupported': 1},
                        'guard': {'frontend-guard': 2, 'unsupported': 1},
                        'driver-error': {'process-error': 2, 'unsupported': 1},
                    }
                    self.assertEqual(report['ycxx_totals'], raw)
                    self.assertEqual(report['evidence_totals']['ycxx'], evidence[outcome])
                    self.assertEqual(report['reference_totals'], {'pass': 2, 'unsupported': 1})
