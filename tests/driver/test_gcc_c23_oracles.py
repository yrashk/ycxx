"""Checks for the literal GCC C23 test metadata adapter."""

from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

from . import gcc_c23_oracles as oracle
from .transcript import Run, Transcript


CASE_PATH = oracle.CASE_DIRECTORY / 'c23-example.c'
COMPILE = b'/* { dg-do compile } */\n'
PREPROCESS = b'/* { dg-do preprocess } */\n'
OPTIONS = b'/* { dg-options "-std=c23 -pedantic" } */\n'


class GCCC23Oracle(unittest.TestCase):
    def test_accept_literal_preprocess_expectations(self):
        source = (PREPROCESS + b'/* { dg-options "-std=c23 -pedantic-errors -Wsystem-headers" } */\n'
                  b'#error reason /* { dg-error "reason" } */\n')
        case = oracle.classify(CASE_PATH, 'source-digest', source)
        self.assertEqual(case.phase, 'preprocess')
        self.assertEqual(case.expected_preprocess, 'rejected')
        self.assertFalse(case.expected_syntax)
        self.assertEqual(case.options, ('-std=c23', '-pedantic-errors', '-Wsystem-headers'))
        self.assertFalse(case.deferred)
        compile_only = oracle.classify(CASE_PATH, 'source-digest', source.replace(PREPROCESS, COMPILE))
        self.assertEqual(compile_only.deferred, 'other-compiler-flags')

    def test_preprocess_uses_its_own_capability_and_ignores_diagnostics_in_stdout(self):
        case = oracle.classify(CASE_PATH, 'source-digest', PREPROCESS + OPTIONS)
        compiler = SimpleNamespace(name='clang', standard='c23', exe='/bin/clang', available=True,
                                   target_flags=[], lacks=mock.Mock(return_value=''))
        output = Run(1, 'c23-example.c:1:2: error: from source output', 'clang: error: option not supported', 0)
        with mock.patch.object(Transcript, 'run', return_value=output) as execute:
            result = oracle.observe(case, Path('/external'), compiler, 20, 'spec')
        compiler.lacks.assert_called_once_with('c23-preprocess')
        self.assertEqual(result['verdict'], 'process-error')
        self.assertEqual(result['evidence'], 'process-error')
        self.assertIsNone(result['matches_upstream_preprocess'])
        self.assertEqual(execute.call_args.args,
                         ('preprocess', ['/bin/clang', '-std=c23', '-pedantic', '-E',
                                         '-fno-caret-diagnostics', Path('/external') / CASE_PATH]))

    def test_classify_literal_syntax_metadata_without_string_annotations(self):
        source = (COMPILE + OPTIONS + b'const char *text = "{ dg-do run }";\n'
                  b'const char *url = "https://example.org/{ dg-options \\"bad\\" }";\n'
                  b'// { dg-error "text of the diagnostic" }\n')
        case = oracle.classify(CASE_PATH, 'source-digest', source)
        self.assertEqual(case.options, ('-std=c23', '-pedantic'))
        self.assertEqual(case.directives, ('dg-do', 'dg-error', 'dg-options'))
        self.assertEqual(case.expected_syntax, 'rejected')
        self.assertFalse(hasattr(case, 'literal_expected_errors'))
        self.assertFalse(case.deferred)

    def test_report_unhandled_harness_metadata_as_deferrals(self):
        selections = [
            (b'/* { dg-do compile { target lp64 } } */\n' + OPTIONS, 'other-operation-or-target'),
            (b'/* { dg-do run } */\n' + OPTIONS, 'other-operation-or-target'),
            (COMPILE + OPTIONS + b'/* { dg-do preprocess } */', 'other-operation-or-target'),
            (COMPILE + OPTIONS + b'/* { dg-require-effective-target lp64 } */',
             'other-harness-directives-or-target'),
            (COMPILE + OPTIONS + b'/* { dg-error "" "" { xfail aarch64-*-* } } */',
             'other-harness-directives-or-target'),
            (COMPILE + OPTIONS + b'/* { dg-final { scan-assembler "symbol" } } */',
             'other-harness-directives-or-target'),
            (COMPILE + OPTIONS * 2, 'nonliteral-options'),
            (COMPILE + b'/* { dg-options $options } */', 'nonliteral-options'),
            (COMPILE + b'/* { dg-options "-std=c23 [list -pedantic]" } */', 'other-compiler-flags'),
            (COMPILE + b'/* { dg-options "-std=c23 -Ielsewhere" } */', 'other-compiler-flags'),
            (COMPILE + b'/* { dg-options "-std=c2x" } */', 'other-compiler-flags'),
        ]
        for source, reason in selections:
            with self.subTest(source=source):
                case = oracle.classify(CASE_PATH, 'source-digest', source)
                self.assertEqual(case.deferred, reason)
                self.assertFalse(case.expected_syntax)
                self.assertFalse(case.options)

    def test_source_rejection_is_distinct_from_driver_failure(self):
        syntax = Run(1, '', 'c23-case.c:1:2: error: invalid declaration', 0)
        driver = Run(1, '', 'gcc: error: unrecognized command-line option', 0)
        crashed = Run(1, '', 'c23-case.c:1:2: internal compiler error: assertion', 0)
        self.assertEqual(oracle.action_verdict(syntax), 'rejected')
        self.assertEqual(oracle.action_verdict(driver), 'process-error')
        self.assertEqual(oracle.action_verdict(crashed), 'process-error')
        self.assertEqual(oracle.action_verdict(Run(None, '', '', 0)), 'timeout')

    def test_syntax_invocation_preserves_literal_upstream_options(self):
        case = oracle.classify(CASE_PATH, 'source-digest', COMPILE + OPTIONS)
        compiler = SimpleNamespace(name='clang', standard='c23', exe='/bin/clang', available=True,
                                   target_flags=['--target=aarch64-unknown-linux-gnu'], lacks=lambda _: '')
        with mock.patch.object(Transcript, 'run', return_value=Run(0, '', '', 0)) as execute:
            result = oracle.observe(case, Path('/external'), compiler, 20, 'spec')
        self.assertTrue(result['matches_upstream_syntax'])
        self.assertEqual(execute.call_args.args,
                         ('syntax', ['/bin/clang', '--target=aarch64-unknown-linux-gnu', '-std=c23', '-pedantic',
                                     '-fsyntax-only', '-fno-caret-diagnostics', Path('/external') / CASE_PATH]))

    def test_native_subset_guard_credits_neither_side_of_constraint_pair(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            accepted = CASE_PATH.with_name('c23-valid-return.c')
            rejected = CASE_PATH.with_name('c23-invalid-return.c')
            (root / CASE_PATH).parent.mkdir(parents=True)
            (root / accepted).write_bytes(COMPILE + OPTIONS + b'int f(void) { return 0; }\n')
            (root / rejected).write_bytes(
                COMPILE + OPTIONS + b'void f(void) { return 0; } /* { dg-error "return with a value" } */\n'
            )
            inventory = {str(accepted): 'valid-source-digest', str(rejected): 'invalid-source-digest'}
            compiler = SimpleNamespace(available=True, name='ycxx', standard='c23', exe='/bin/ycxx',
                                       target_flags=[], lacks=lambda _: '', version='test')

            def subset_guard(_, command, **_options):
                return Run(1, '', f'{command[-1]}:3:1: error: unsupported C declarator: return with a value', 0)

            def implements_constraint(_, command, **_options):
                if command[-1] == root / accepted:
                    return Run(0, '', '', 0)
                return Run(1, '', f'{command[-1]}:3:16: error: return with a value in a void function', 0)

            with mock.patch.object(Transcript, 'run', side_effect=subset_guard):
                guarded = oracle.run(root, 'test-revision', inventory, {'ycxx': compiler})
            with mock.patch.object(Transcript, 'run', side_effect=implements_constraint):
                supported = oracle.run(root, 'test-revision', inventory, {'ycxx': compiler})

        self.assertEqual(guarded['case_count'], 2)
        for row in guarded['cases']:
            self.assertNotIn('literal_expected_errors', row)
        self.assertEqual(guarded['totals']['ycxx'], {'rejected': 2})
        self.assertEqual(guarded['matched_upstream_syntax']['ycxx'], 1)
        self.assertEqual(guarded['evidence_totals']['ycxx'], {'frontend-guard': 2})
        self.assertEqual(supported['totals']['ycxx'], {'accepted': 1, 'rejected': 1})
        self.assertEqual(supported['matched_upstream_syntax']['ycxx'], 2)
        self.assertEqual(supported['evidence_totals']['ycxx'], {'verified-acceptance': 1, 'unverified-rejection': 1})

    @mock.patch.object(oracle, 'Transcript', autospec=True)
    def test_incomplete_observation_cannot_match_either_expected_outcome(self, transcript):
        root = Path('/external')
        compiler = SimpleNamespace(name='ycxx', standard='c23', exe='/bin/ycxx', available=True,
                                   target_flags=[], lacks=lambda _: '')
        for operation in (COMPILE, PREPROCESS):
            for status in (0, 1):
                marker = b'#error stop /* { dg-error "" } */\n' if status else b''
                case = oracle.classify(CASE_PATH, 'source-digest', operation + OPTIONS + marker)
                expected = case.expected_syntax if operation == COMPILE else case.expected_preprocess
                self.assertEqual(expected, 'rejected' if status else 'accepted')
                diagnostic = f'{root / CASE_PATH}:3:2: error: stop' if status else ''
                for verdict, failure in (('output-limit', {'output_limit': True}),
                                         ('lifecycle-error', {'lifecycle_error': True})):
                    with self.subTest(phase=case.phase, status=status, verdict=verdict):
                        transcript.return_value.run.return_value = Run(status, 'prefix', diagnostic, 0, **failure)
                        result = oracle.observe(case, root, compiler, 20, 'spec')
                        self.assertGreater(transcript.call_args.kwargs['split_limit'], 0)
                        self.assertEqual(result['exit_status'], status)
                        self.assertEqual(result['verdict'], verdict)
                        self.assertEqual(result['evidence'], verdict)
                        self.assertIsNone(result[f'matches_upstream_{case.phase}'])

    def test_only_expected_acceptance_gets_credit(self):
        compiler = SimpleNamespace(name='ycxx')
        for operation in (COMPILE, PREPROCESS):
            case = oracle.classify(CASE_PATH, 'source-digest', operation + OPTIONS)
            with self.subTest(phase=case.phase):
                accepted = Run(0, '', '', 0)
                rejected = Run(1, '', 'example.c:3:1: error: invalid declaration', 0)
                self.assertEqual(oracle.capability_evidence(case, compiler, 'accepted', 'accepted', accepted),
                                 'verified-acceptance')
                self.assertEqual(oracle.capability_evidence(case, compiler, 'accepted', 'rejected', rejected),
                                 'unverified-rejection')

    def test_unsupported_phase_does_not_invoke_compiler(self):
        compiler = SimpleNamespace(available=True, standard='c23', lacks=lambda phase: f'missing {phase}')
        for operation in (COMPILE, PREPROCESS):
            case = oracle.classify(CASE_PATH, 'source-digest', operation + OPTIONS)
            with self.subTest(phase=case.phase), mock.patch.object(Transcript, 'run') as execute:
                result = oracle.observe(case, Path('/external'), compiler, 20, 'spec')
                execute.assert_not_called()
                self.assertEqual(result['verdict'], 'unsupported')
                self.assertEqual(result['evidence'], 'unsupported')
                self.assertEqual(result['reason'], f'missing c23-{case.phase}')

    def test_unlocated_driver_errors_keep_raw_source_rejection(self):
        root = Path('/external')
        source = COMPILE + OPTIONS + b'#error stop /* { dg-error "" } */\n'
        case = oracle.classify(CASE_PATH, 'source-digest', source)
        diagnosed = f'{root / CASE_PATH}:3:2: error: stop'
        controls = (('ycxx', 'ycxx: error'), ('gcc', 'gcc: error'), ('gcc', 'cc1: fatal error'),
                    ('gcc', 'x86_64-linux-gnu-gcc-16: error'), ('clang', 'clang: error'),
                    ('clang', 'clang-23: error'), ('clang', 'error'))
        for name, prefix in controls:
            compiler = SimpleNamespace(name=name, standard='c23', exe=f'/bin/{name}', available=True,
                                       target_flags=[], lacks=lambda _: '')
            option_error = f'{prefix}: unsupported option "-std=c23"'
            for failure in (Run(1, '', f'{option_error}\n{diagnosed}', 0), Run(1, option_error, diagnosed, 0)):
                with self.subTest(prefix=prefix, stdout=failure.stdout), \
                        mock.patch.object(Transcript, 'run', return_value=failure):
                    result = oracle.observe(case, root, compiler, 20, 'spec')
                    self.assertEqual(result['verdict'], 'rejected')
                    self.assertTrue(result['matches_upstream_syntax'])
                    self.assertEqual(result['evidence'], 'process-error')

    def test_preprocess_stdout_is_not_a_driver_diagnostic(self):
        root = Path('/external')
        source = PREPROCESS + OPTIONS + b'#error reject this input /* { dg-error "reject this input" } */\n'
        case = oracle.classify(CASE_PATH, 'source-digest', source)
        compiler = SimpleNamespace(name='clang', standard='c23', exe='/bin/clang', available=True,
                                   target_flags=[], lacks=lambda _: '')
        failure = Run(1, 'clang: error: source text', f'{root / CASE_PATH}:3:2: error: reject this input', 0)
        with mock.patch.object(Transcript, 'run', return_value=failure):
            result = oracle.observe(case, root, compiler, 20, 'spec')
        self.assertTrue(result['matches_upstream_preprocess'])
        self.assertEqual(result['evidence'], 'unverified-rejection')

    def test_syntax_stdout_ice_takes_priority_over_stderr_frontend_guard(self):
        root = Path('/external')
        case = oracle.classify(CASE_PATH, 'source-digest', COMPILE + OPTIONS)
        compiler = SimpleNamespace(name='ycxx', standard='c23', exe='/bin/ycxx', available=True,
                                   target_flags=[], lacks=lambda _: '')
        path = root / CASE_PATH
        failure = Run(1, f'{path}:1:1: internal compiler error: interrupted',
                      f'{path}:1:1: error: unsupported C declarator', 0)
        with mock.patch.object(Transcript, 'run', return_value=failure):
            result = oracle.observe(case, root, compiler, 20, 'spec')
        self.assertEqual(result['verdict'], 'process-error')
        self.assertIsNone(result['matches_upstream_syntax'])
        self.assertEqual(result['evidence'], 'process-error')

    def test_error_limit_footer_keeps_diagnostic_evidence_unverified(self):
        root = Path('/external')
        source = COMPILE + OPTIONS + b'#error reject this input /* { dg-error "reject this input" } */\n'
        case = oracle.classify(CASE_PATH, 'source-digest', source)
        compiler = SimpleNamespace(name='clang', standard='c23', exe='/bin/clang', available=True,
                                   target_flags=[], lacks=lambda _: '')
        failure = Run(1, '', f'{root / CASE_PATH}:3:2: error: reject this input\n'
                             'fatal error: too many errors emitted, stopping now [-ferror-limit=]', 0)
        with mock.patch.object(Transcript, 'run', return_value=failure):
            result = oracle.observe(case, root, compiler, 20, 'spec')
        self.assertTrue(result['matches_upstream_syntax'])
        self.assertEqual(result['evidence'], 'unverified-rejection')

    def test_error_directives_only_set_expected_verdict(self):
        root = Path('/external')
        compiler = SimpleNamespace(name='ycxx', standard='c23', exe='/bin/ycxx', available=True,
                                   target_flags=[], lacks=lambda _: '')
        fixtures = (
            b'/* { dg-error "bad input" } */',
            b'/* { dg-error "" } */',
            b'/* { dg-error "bad .* input" } */',
            b'/* { dg-error "bad input" "" 0 } */',
            b'/* { dg-error "bad input" } { dg-error "bad .* input" } */',
        )
        for marker in fixtures:
            case = oracle.classify(CASE_PATH, 'source-digest', COMPILE + OPTIONS + marker)
            diagnostic = f'{root / CASE_PATH}:3:1: error: bad input'
            for rejected in (Run(1, '', diagnostic, 0), Run(1, diagnostic, '', 0)):
                with self.subTest(marker=marker, stdout=rejected.stdout), \
                        mock.patch.object(Transcript, 'run', return_value=rejected):
                    result = oracle.observe(case, root, compiler, 20, 'spec')
                    self.assertEqual(result['verdict'], 'rejected')
                    self.assertTrue(result['matches_upstream_syntax'])
                    self.assertEqual(result['evidence'], 'unverified-rejection')
        with mock.patch.object(Transcript, 'run', return_value=Run(0, '', '', 0)):
            result = oracle.observe(case, root, compiler, 20, 'spec')
        self.assertFalse(result['matches_upstream_syntax'])
        self.assertEqual(result['evidence'], 'unexpected-acceptance')

    def test_report_preserves_deferred_roots_separate_from_unavailable_compiler(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            second = CASE_PATH.with_name('c23-run.c')
            (root / CASE_PATH).parent.mkdir(parents=True)
            (root / CASE_PATH).write_bytes(COMPILE + OPTIONS)
            (root / second).write_bytes(b'/* { dg-do run } */\n' + OPTIONS)
            compiler = SimpleNamespace(available=False, why_missing='C compiler unavailable', version='')
            inventory = {str(CASE_PATH): 'one', str(second): 'two', str(second.with_name('companion.c')): 'three'}
            with mock.patch.object(Transcript, 'run', side_effect=AssertionError('compiler was called')):
                result = oracle.run(root, 'test-revision', inventory, {'ycxx': compiler})
        self.assertEqual(result['case_count'], 2)
        self.assertEqual(result['totals']['ycxx'], {'compiler-unavailable': 1, 'deferred': 1})
        self.assertEqual(result['matched_upstream_syntax'], {'ycxx': 0})
        self.assertEqual(result['evidence_totals']['ycxx'], {'compiler-unavailable': 1, 'deferred': 1})


if __name__ == '__main__':
    unittest.main()
