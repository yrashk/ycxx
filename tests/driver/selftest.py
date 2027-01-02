"""The driver's self-test (the policy stage runs it): python3 -m unittest tests.driver.selftest

The fixtures (tests/driver/fixtures/<suite>/...) are tests that must come out a given way; each
says which in its `// FIXTURE: <code>` line. They run with Clang (else GCC) as the compiler
under test, so a driver that passes everything, or fails everything, is caught. The rest checks
the parts that need no compiler: markers, the incremental format, sharding, state and selection.
"""
import json, os, re, runpy, shutil, subprocess, sys, tempfile, unittest
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
from unittest import mock

from . import discover, incremental, kinds, main as driver, openmp_oracles, pp_tokens, state, toolchain
from .transcript import Run, Transcript
# Include the compiler-independent cross-target runner controls in the policy stage.
from .test_c23_gate import C23Gate
from .test_c23_gate_rows import C23GateRows
from .test_gate_policy import GatePolicy, WorkflowContract
from .test_c23_freestanding import FreestandingInputs
from .test_c23_freestanding_result import FreestandingResult
from .test_c23_native_peer_cases import NativePeerCases
from .test_c23_structures_peers import RecordAbiPeers
from .test_c23_stack_positions import StackPositions

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
FIXTURES = HERE / 'fixtures'


class C23Fixtures(unittest.TestCase):
    def test_c23_profile_cli_is_ycxx_only(self):
        self.assertIsNone(driver.parse_args([]).c23_compat)
        for profile in ('spec', 'gcc', 'clang'):
            args = driver.parse_args(['--cxx', 'ycxx', f'--c23-compat={profile}'])
            self.assertEqual(args.c23_compat, profile)
        with redirect_stderr(StringIO()), self.assertRaises(SystemExit) as error:
            driver.parse_args(['--c23-compat=other'])
        self.assertEqual(error.exception.code, driver.EXIT_USAGE)
        for second in ('gcc', 'clang'):
            with redirect_stderr(StringIO()), self.assertRaises(SystemExit) as repeated:
                driver.parse_args(['--c23-compat=gcc', '--c23-compat', second])
            self.assertEqual(repeated.exception.code, driver.EXIT_USAGE)
        for peer in ('gcc', 'clang'):
            output = StringIO()
            with (self.subTest(peer=peer), mock.patch.dict(os.environ),
                  mock.patch.object(toolchain, 'discover', side_effect=AssertionError),
                  redirect_stdout(output), redirect_stderr(output)):
                status = driver.main(['--list', '--cxx', peer, '--c23-compat=spec'])
                self.assertEqual(status, driver.EXIT_USAGE, output.getvalue())
                self.assertIn('--c23-compat', output.getvalue())

    def test_c23_profile_fixture_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            path = repo / 'mode.accept.c'
            path.write_text('int value = VALUE;\n')
            cut = toolchain.Compiler('ycxx', 'ycxx', {'syntax'}, standard='c23')
            flags = ['-pedantic-errors', '-DVALUE=7']
            for profile in (None, 'spec', 'gcc', 'clang'):
                ctx = kinds.Ctx(repo, cut, {'ycxx': cut}, 'clang', repo / 'work', 15, c23_compat=profile)
                selected = [f'-fcompat={profile}'] if profile else []
                for fixture in ([], selected) if profile else ([], ['-fcompat=gcc']):
                    with self.subTest(profile=profile, fixture=fixture):
                        test = discover.Test('own/c23/mode.accept.c', path, 'own', 'accept',
                                             {'FLAGS': [' '.join(flags + fixture)]})
                        with mock.patch.object(kinds, 'run', return_value=Run(0, '', '', 0)) as run:
                            code, output, _ = kinds.execute(test, ctx)
                        self.assertEqual(code, 'PASS', output)
                        run.assert_called_once()
                        self.assertEqual(run.call_args.args[2], cut.syntax(path, flags + (selected or fixture)))

            ctx = kinds.Ctx(repo, cut, {'ycxx': cut}, 'clang', repo / 'work', 15, c23_compat='gcc')
            for selectors, want in [(('clang',), 'UNSUPPORTED'), (('gcc', 'gcc'), 'UNRESOLVED'),
                                    (('clang', 'gcc'), 'UNRESOLVED')]:
                with self.subTest(selectors=selectors), mock.patch.object(kinds, 'run') as run:
                    test = discover.Test('own/c23/mode.accept.c', path, 'own', 'accept',
                                         {'FLAGS': ['-DVALUE=7', *(f'-fcompat={s}' for s in selectors)]})
                    code, output, steps = kinds.execute(test, ctx)
                    self.assertEqual(code, want, output)
                    if want == 'UNSUPPORTED':
                        self.assertIn('-fcompat=clang', output)
                        self.assertIn('-fcompat=gcc', output)
                    self.assertEqual(steps, [])
                    run.assert_not_called()

    def test_c23_profile_stage_and_peer_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            compilers = {name: toolchain.Compiler(name, name, {'syntax', 'preprocess', 'run'}, standard='c23')
                         for name in ('ycxx', 'clang')}
            cut = compilers['ycxx']
            ctx = kinds.Ctx(repo, cut, compilers, 'clang', repo / 'work', 15, c23_compat='spec')

            def commands(name, kind, source, result, directives=None, context=ctx):
                path = repo / name
                path.write_text(source)
                test = discover.Test('own/c23/' + name, path, 'own', kind, directives or {})
                with mock.patch.object(kinds, 'run', return_value=result) as run:
                    code, output, _ = kinds.execute(test, context)
                self.assertEqual(code, 'PASS', output)
                return [call.args[2] for call in run.call_args_list]

            bad = repo / 'mode.reject.c'
            result = Run(1, '', f'{bad}:2:5: error: conflicting declaration\n', 0)
            self.assertEqual(commands(bad.name, 'reject', 'int x;\nint x[2]; //! error:5\n', result),
                             [cut.syntax(bad, ['-fcompat=spec'])])

            pp = repo / 'mode.pp.c'
            output = Run(0, 'int x = 7;\n', '', 0)
            self.assertEqual(commands(pp.name, 'preprocess', 'int x = VALUE;\n', output, {'FLAGS': ['-DVALUE=7']}),
                             [cut.preprocess(pp, ['-DVALUE=7', '-fcompat=spec']),
                              compilers['clang'].preprocess(pp, ['-DVALUE=7'])])

            peers = ['provider.c', 'observer.cpp']
            for name in peers:
                (repo / name).touch()
            success = Run(0, '', '', 0)
            c_peer, cpp_peer, build, execute = commands('mode.run.c', 'run', 'int main(void) { return 0; }\n',
                                                        success, {'PEER': peers})
            self.assertIn('-std=c23', c_peer)
            self.assertIn('-std=c++26', cpp_peer)
            self.assertEqual([arg for arg in build if str(arg).startswith('-fcompat=')], ['-fcompat=spec'])
            for command in (c_peer, cpp_peer, execute):
                self.assertFalse(any(str(arg).startswith('-fcompat=') for arg in command), command)

            cpp = toolchain.Compiler('ycxx', 'ycxx', {'syntax'}, standard='c++26')
            cpp_ctx = kinds.Ctx(repo, cpp, {'ycxx': cpp}, 'clang', repo / 'work', 15, c23_compat='spec')
            self.assertEqual(commands('mode.accept.cpp', 'accept', 'int x;\n', success, context=cpp_ctx),
                             [cpp.syntax(repo / 'mode.accept.cpp')])


    def test_discovery_and_stage_names(self):
        with tempfile.TemporaryDirectory() as tmp:
            tests = Path(tmp)
            own = tests / 'own' / 'c23'
            own.mkdir(parents=True)
            for name in ('case.accept.c', 'case.reject.c', 'case.pp.c', 'case.run.c', 'helper.c', 'case.run.cpp'):
                (own / name).touch()
            cases = {test.path.name: (test.kind, test.standard, test.stage) for test in discover.discover(tests)}
        self.assertEqual(cases, {'case.accept.c': ('accept', 'c23', 'core'),
                                 'case.reject.c': ('reject', 'c23', 'core'),
                                 'case.pp.c': ('preprocess', 'c23', 'core'),
                                 'case.run.c': ('run', 'c23', 'core'),
                                 'case.run.cpp': ('run', 'c++26', 'core')})

    def test_c23_discovery_stays_in_own_c23(self):
        with tempfile.TemporaryDirectory() as tmp:
            tests = Path(tmp)
            files = ('own/c23/nested/positive.accept.c', 'own/c23/positive.run.c',
                     'draft/outside.run.c', 'other/outside.accept.c',
                     'own/outside.reject.c', 'own/c23-extra/outside.pp.c',
                     'draft/cxx.run.cpp', 'other/cxx.accept.cpp')
            for name in files:
                path = tests / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            (tests / 'own/c23/aliased.run.c').symlink_to(tests / 'draft/outside.run.c')
            discovered = {test.id for test in discover.discover(tests)}
        self.assertEqual(discovered, {'own/c23/nested/positive.accept.c', 'own/c23/positive.run.c',
                                      'draft/cxx.run.cpp', 'other/cxx.accept.cpp'})

    def test_wg14_c23_discovery_and_containment(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            tests = repo / 'tests'
            wg14 = tests / 'wg14' / 'c23'
            candidates = ('wg14/c23/compatible.accept.c', 'wg14/c23/diagnostics/constraint.reject.c',
                          'wg14/c23/macros.pp.c', 'wg14/c23/observed.run.c', 'wg14/c23/printed.example.c',
                          'wg14/c23/cxx.accept.cpp', 'wg14/c23/unsupported.incr',
                          'wg14/c23-extra/outside.reject.c', 'wg14/other/c23/outside.reject.c',
                          'draft/c23/old.reject.c', 'draft/cxx.accept.cpp', 'own/c23/case.run.c',
                          'own/cpp/case.run.cpp', 'own/c23-extra/outside.reject.c')
            for name in candidates:
                path = tests / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            external = repo / 'external'
            external.mkdir()
            (external / 'outside.reject.c').touch()
            (wg14 / 'linked-internal.reject.c').symlink_to(wg14 / 'diagnostics' / 'constraint.reject.c')
            (wg14 / 'linked-external.reject.c').symlink_to(external / 'outside.reject.c')
            (wg14 / 'linked-directory').symlink_to(external, target_is_directory=True)
            (tests / 'own/c23/linked-wg14.reject.c').symlink_to(wg14 / 'diagnostics' / 'constraint.reject.c')

            def labels():
                return {test.id: (test.suite, test.kind, test.standard, test.stage) for test in discover.discover(tests)}

            existing = {'draft/cxx.accept.cpp': ('draft', 'accept', 'c++26', 'core'),
                        'own/c23/case.run.c': ('own', 'run', 'c23', 'core'),
                        'own/cpp/case.run.cpp': ('own', 'run', 'c++26', 'core')}
            self.assertEqual(labels(), existing | {
                'wg14/c23/compatible.accept.c': ('wg14', 'accept', 'c23', 'core'),
                'wg14/c23/diagnostics/constraint.reject.c': ('wg14', 'reject', 'c23', 'core'),
                'wg14/c23/macros.pp.c': ('wg14', 'preprocess', 'c23', 'core'),
                'wg14/c23/observed.run.c': ('wg14', 'run', 'c23', 'core'),
            })
            wg14.rename(repo / 'detached-c23')
            wg14.symlink_to(external, target_is_directory=True)
            self.assertEqual(labels(), existing)

    def test_wg14_driver_uses_exact_source_root_and_test_id(self):
        with tempfile.TemporaryDirectory() as tmp:
            # Model macOS's symlinked temporary root on every host. The driver
            # resolves its repository before making resolved filters relative to TESTS.
            checkout = Path(tmp) / 'checkout'
            checkout.mkdir()
            alias = Path(tmp) / 'alias'
            alias.symlink_to(checkout, target_is_directory=True)
            repo = alias.resolve()
            tests = repo / 'tests'
            reject = 'wg14/c23/diagnostics/constraint.reject.c'
            accept = 'wg14/c23/diagnostics/compatible.accept.c'
            own = 'own/c23/constraint.reject.c'
            cpp = 'draft/constraint.reject.cpp'
            for name in (reject, accept, own, cpp, 'wg14/c23-extra/constraint.reject.c'):
                path = tests / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            compilers = {'ycxx': toolchain.Compiler('ycxx', None)}

            def listed(*what, status=0):
                prior_directory = Path.cwd()
                try:
                    os.chdir(alias)
                    with (mock.patch.multiple(driver, REPO=repo, TESTS=tests),
                          mock.patch.object(toolchain, 'discover', return_value=compilers),
                          mock.patch.dict(os.environ, {'YCXX_TEST_DAEMON': '0'}),
                          redirect_stdout(StringIO()) as stdout, redirect_stderr(StringIO()) as stderr):
                        actual = driver.main(['--list', '--no-state', '--branch', 'test', *what])
                finally:
                    os.chdir(prior_directory)
                self.assertEqual(actual, status, stderr.getvalue())
                rows = [line.split('\t')[0] for line in stdout.getvalue().splitlines() if not line.startswith('#')]
                return rows, stdout.getvalue()

            rows, output = listed('core', 'tests/wg14/c23')
            self.assertEqual(rows, [accept, reject])
            self.assertIn('# core: 2 tests', output)
            self.assertEqual(listed('tests/' + reject)[0], [reject])
            self.assertEqual(listed('core', 'tests/own/c23')[0], [own])
            self.assertEqual(listed('core', 'tests/draft')[0], [cpp])
            self.assertEqual(listed('rest', 'tests/wg14/c23')[0], [])
            self.assertEqual(listed('tests/wg14/c23-extra', status=driver.EXIT_USAGE)[0], [])

    def test_wg14_diagnostic_preserves_dialect_and_exact_location(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            tests = repo / 'tests'
            wg14 = tests / 'wg14/c23/diagnostics'
            wg14.mkdir(parents=True)
            incompatible = wg14 / 'incompatible.reject.c'
            compatible = wg14 / 'compatible.accept.c'
            dialect = wg14 / 'dialect.accept.c'
            draft = wg14 / 'draft.accept.c'
            incompatible.write_text('// REQUIRES: c23-syntax\n// FLAGS: -pedantic-errors\n'
                                    'int witness;\nint witness[2]; //! error:5\n')
            compatible.write_text('// FLAGS: -pedantic-errors\nint witness;\nint witness;\n')
            dialect.write_text('// FLAGS: -std=c17\nint witness;\n')
            draft.write_text('// DRAFT-PART: unused.cpp\nint witness;\n')
            found = {test.path.name: test for test in discover.discover(tests)}
            self.assertEqual(set(found), {incompatible.name, compatible.name, dialect.name, draft.name})
            compiler = toolchain.Compiler('ycxx', 'compiler-stub', {'syntax'}, standard='c23')
            ctx = kinds.Ctx(repo, compiler, {'ycxx': compiler}, 'clang', repo / 'work', 1)

            def check(path, result, want):
                with mock.patch.object(kinds, 'run', return_value=result) as compile_source:
                    code, output, _ = kinds.execute(found[path.name], ctx)
                self.assertEqual(code, want, output)
                compile_source.assert_called_once()
                self.assertEqual(compile_source.call_args.args[2],
                                 ['compiler-stub', '-std=c23', '-fsyntax-only', '-pedantic-errors', path])

            check(compatible, Run(0, '', '', 0), 'PASS')
            check(incompatible, Run(1, '', f'{incompatible}:4:5: error: incompatible declaration\n', 0), 'PASS')
            check(incompatible, Run(1, '', f'{incompatible}:4:6: error: incompatible declaration\n', 0), 'FAIL')

            compiler.features.clear()
            controls = ((incompatible, 'UNSUPPORTED', 'cannot do "syntax"'),
                        (dialect, 'UNRESOLVED', 'must preserve the test dialect'),
                        (draft, 'UNRESOLVED', 'C23 fixtures do not support DRAFT-PART'))
            for path, want, reason in controls:
                with self.subTest(path=path.name), mock.patch.object(kinds, 'run', side_effect=AssertionError):
                    code, output, steps = kinds.execute(found[path.name], ctx)
                    self.assertEqual(code, want, output)
                    self.assertIn(reason, output)
                    self.assertEqual(steps, [])

    def test_preprocessing_tokens_use_the_source_standard(self):
        source = r'R"(x)" "a"suffix <:: ^ ^ ^^ <=> ->* .* [: :] \u00F8'
        self.assertEqual(pp_tokens.spellings(source, standard='c23'),
                         ['R', '"(x)"', '"a"', 'suffix', '<:', ':', '^', '^', '^', '^',
                          '<=', '>', '->', '*', '.', '*', '[', ':', ':', ']', 'ø'])
        self.assertEqual(pp_tokens.spellings(source),
                         ['R"(x)"', '"a"suffix', '<', '::', '^', '^', '^^',
                          '<=>', '->*', '.*', '[:', ':]', r'\u00F8'])

    def test_c23_preprocessing_identifier_spelling(self):
        raw = 'a·b ø 1a·b 1\'a·b'
        escaped = r"a\U000000b7b \u00F8 1a\u00B7b 1'a\u00B7b"
        for source in (raw, escaped):
            self.assertEqual(pp_tokens.spellings(source, standard='c23'),
                             ['a·b', 'ø', '1a·b', "1'a·b"])
        for source in ['a\u1c89b', r'a\U00001c89b']:
            self.assertEqual(pp_tokens.spellings(source, standard='c23'), ['a\u1c89b'])
        for source in ('a · b', 'a²b', r'a\u00B2b', r'a\uD800b', r'a\U00110000b'):
            self.assertGreater(len(pp_tokens.spellings(source, standard='c23')), 1)
        self.assertEqual(pp_tokens.spellings(r'a\u00B2b', standard='c23'), ['a', r'\u00B2', 'b'])
        self.assertEqual(pp_tokens.spellings(r'a \ u00B2b', standard='c23'), ['a', '\\', 'u00B2b'])
        self.assertEqual(pp_tokens.spellings('a\u00a0b', standard='c23'), ['a', '\u00a0', 'b'])
        quoted = r'"\u00F8" u8"ø"'
        self.assertEqual(pp_tokens.spellings(quoted, standard='c23'), [r'"\u00F8"', 'u8"ø"'])

    def test_ordered_c23_translation_units(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp).resolve()
            root = folder / 'program.run.c'
            sources = ['caller.c', 'provider.c']
            for name in sources:
                (folder / name).touch()
            root.write_text(''.join(f'// DRAFT-UNIT: {name}\n' for name in sources))
            test = discover.Test('own/c23/program.run.c', root, 'own', 'run',
                                 discover.directives_of(root.read_text()))
            self.assertEqual(kinds.draft_units(test), [(folder / name, None) for name in sources])
            for name in sources:
                self.assertEqual(state.affected([f'tests/own/c23/{name}'], [test])[0], [test])
            (folder / 'provider.c').unlink()
            self.assertEqual(state.affected(['tests/own/c23/provider.c'], [test])[0], [test])
            (folder / 'provider.c').touch()
            header = folder / 'api.h'
            header.touch()
            test.directives['DRAFT-UNIT'].append('api.h @include')
            self.assertEqual(kinds.draft_units(test)[-1], (header, '@include'))
            self.assertEqual(state.affected(['tests/own/c23/api.h'], [test])[0], [test])
            (folder / 'alias.h').symlink_to(header)
            test.directives['DRAFT-UNIT'][-1] = 'alias.h @include'
            with self.assertRaisesRegex(kinds.Unresolved, 'must name a .h textual header directly'):
                kinds.draft_units(test)
            test.directives['DRAFT-UNIT'].pop()
            for declaration in ('provider.c module_name', 'api.h @header'):
                test.directives['DRAFT-UNIT'][1] = declaration
                with self.assertRaisesRegex(kinds.Unresolved, 'C23 DRAFT-UNIT expects a .c source'):
                    kinds.draft_units(test)
            alias = folder / 'alias.c'
            (folder / 'provider.cpp').touch()
            test.directives['DRAFT-UNIT'][1] = 'provider.cpp'
            with self.assertRaisesRegex(kinds.Unresolved, 'must name a sibling .c basename'):
                kinds.draft_units(test)
            test.directives['DRAFT-UNIT'][1] = alias.name
            for target in ('provider.cpp', 'provider.c'):
                alias.symlink_to(folder / target)
                with self.assertRaisesRegex(kinds.Unresolved, 'must name a .c source directly'):
                    kinds.draft_units(test)
                alias.unlink()

    def test_ordered_c23_link_uses_declared_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            root = repo / 'ordered.run.c'
            sources = ['provider.c', 'caller.c']
            for source in sources:
                (repo / source).touch()
            (repo / 'provider.c').write_text('char const *example = "//! error";\n')
            (repo / 'api.h').touch()
            test = discover.Test('own/c23/ordered.run.c', root, 'own', 'run',
                                 {'DRAFT-UNIT': [*sources, 'api.h @include'], 'FLAGS': ['-I inc -L libs']})
            cut = toolchain.Compiler('ycxx', 'ycxx', {'run'}, standard='c23')
            ctx = kinds.Ctx(repo, cut, {'ycxx': cut}, 'clang', repo / 'work', 1)
            commands = []

            def record_command(_, step, argv, timeout, *, cwd):
                commands.append((step, argv))
                if step == 'link':
                    self.assertEqual(cwd, repo.resolve())
                    self.assertIn('libs', argv)
                if step.startswith('compile '):
                    self.assertEqual(cwd, repo.resolve())
                    self.assertIn('inc', argv)
                    Path(argv[argv.index('-o') + 1]).touch()
                return Run(0, '', '', 0)

            with mock.patch.object(kinds, 'run', side_effect=record_command):
                code, output, _ = kinds.execute(test, ctx)
            self.assertEqual(code, 'PASS', output)
            self.assertEqual([step for step, _ in commands], ['compile provider.c', 'compile caller.c', 'link', 'run'])
            self.assertTrue(all(argv[1] == '-std=c23' for _, argv in commands[:-1]))
            self.assertEqual([Path(arg).name for arg in commands[2][1] if Path(arg).suffix == '.o'],
                             ['provider.o', 'caller.o'])

            # A successful compiler exit alone cannot satisfy the object contract.
            with mock.patch.object(kinds, 'run', return_value=Run(0, '', '', 0)) as run:
                code, output, _ = kinds.execute(test, ctx)
            self.assertEqual(code, 'UNRESOLVED', output)
            self.assertIn('compile provider.c did not produce an object', output)
            run.assert_called_once()

    def test_ordered_c23_rejects_other_inputs_before_compiling(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            (repo / 'caller.c').touch()
            (repo / 'peer.c').touch()
            compiler = toolchain.Compiler('gcc', 'gcc', {'run', 'syntax'}, standard='c23')
            ctx = kinds.Ctx(repo, compiler, {'gcc': compiler}, 'gcc', repo / 'work', 1)
            for kind, extra in [('accept', {}), ('run', {'PEER': ['peer.c']}),
                                ('run', {'FLAGS': ['peer.c']}), ('run', {'FLAGS': ['-std=c17']})]:
                with self.subTest(kind=kind, extra=extra), mock.patch.object(kinds, 'run') as run:
                    path = repo / f'ordered.{kind}.c'
                    test = discover.Test('own/c23/' + path.name, path, 'own', kind,
                                         {'DRAFT-UNIT': ['caller.c'], **extra})
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, 'UNRESOLVED', output)
                    run.assert_not_called()

    def test_fixture_flags_cannot_switch_dialect(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            compiler = toolchain.Compiler('gcc', 'gcc', {'syntax'}, standard='c23')
            ctx = kinds.Ctx(repo, compiler, {'gcc': compiler}, 'gcc', repo / 'work', 1)
            fixture = repo / 'dialect.accept.c'
            fixture.touch()
            for flags in ('-std=c17', '-ansi', '-x c++', '-xc++', '@options', '-fproposal=example'):
                with self.subTest(flags=flags):
                    test = discover.Test('own/dialect.accept.c', fixture, 'own', 'accept', {'FLAGS': [flags]})
                    code, output, steps = kinds.execute(test, ctx)
                    self.assertEqual(code, 'UNRESOLVED')
                    self.assertIn('must preserve the test dialect', output)
                    self.assertEqual(steps, [])

    def test_fixture_flags_reject_competing_actions_and_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            compiler = toolchain.Compiler('gcc', 'gcc', {'syntax'}, standard='c23')
            ctx = kinds.Ctx(repo, compiler, {'gcc': compiler}, 'gcc', repo / 'work', 1)
            fixture = repo / 'flags.accept.c'
            fixture.touch()
            blocked = ('-E', '-M', '-MM', '-###', '--preprocess', '--preproc', '--dep',
                       '-print-file-name=include', '--precompile', '--driver-mode=cpp',
                       '-Xclang=-E', '-Xpreprocessor -E', '-Wp,-M', '-Wl,helper.o',
                       '--config=test.cfg', '-specs=test.specs', '-ooutput', '--output=output',
                       '-Bcompilers', '-B compilers', '-fuse-ld=alternate', '--ld-path=alternate',
                       '-fpreprocessed', '-x c++', '-std=c17', '--target=arm64-apple-darwin',
                       '--sysroot alternate', '-- helper.c', '-', 'helper.c', '-include',
                       '-I @options', '-D -E')
            for flags in blocked:
                with self.subTest(flags=flags), mock.patch.object(kinds, 'run', side_effect=AssertionError):
                    test = discover.Test('own/flags.accept.c', fixture, 'own', 'accept', {'FLAGS': [flags]})
                    code, output, steps = kinds.execute(test, ctx)
                    self.assertEqual(code, 'UNRESOLVED', output)
                    self.assertIn('C23 fixture FLAGS', output)
                    self.assertEqual(steps, [])

    def test_c23_peer_flags_preserve_stage_and_source(self):
        compilers = toolchain.discover(REPO, standard='c23')
        peers = [compilers[name] for name in toolchain.ORACLES if compilers[name].available]
        if not peers:
            self.skipTest('needs a pinned C23 peer')
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            invalid = repo / 'invalid.accept.c'
            invalid.write_text('int invalid(void) { return ; ; }\n')
            needs_macro = repo / 'needs-macro.accept.c'
            needs_macro.write_text('int declared = 9;\n#define declared undeclared_name\n'
                                   'int witness(void) { return declared; }\n')
            no_main = repo / 'no-main.run.c'
            no_main.write_text('int isolate(void) { return 0; }\n')
            (repo / 'helper.c').write_text('int main(void) { return 0; }\n')
            include = repo / 'inc'
            include.mkdir()
            (include / 'forced.h').write_text('#define FROM_HEADER 7\n')
            valid = repo / 'valid.run.c'
            valid.write_text('int main(void) { return FROM_HEADER == EXPECTED ? 0 : 1; }\n')
            cases = ((invalid, 'accept', '', 'FAIL'), (invalid, 'accept', '-E', 'UNRESOLVED'),
                     (needs_macro, 'accept', '', 'FAIL'),
                     (needs_macro, 'accept', '-fpreprocessed', 'UNRESOLVED'),
                     (no_main, 'run', '', 'FAIL'), (no_main, 'run', 'helper.c', 'UNRESOLVED'),
                     (valid, 'run', '-O2 -Wall -Werror -I inc -D EXPECTED=7 -U UNUSED -include forced.h', 'PASS'),
                     (valid, 'run', '-Og -Wall -Iinc -DEXPECTED=7 -include forced.h', 'PASS'))
            for compiler in peers:
                ctx = kinds.Ctx(repo, compiler, compilers, 'clang', repo / 'work', 15)
                for path, kind, flags, expected in cases:
                    with self.subTest(compiler=compiler.name, fixture=path.name, flags=flags):
                        test = discover.Test(f'own/{path.name}', path, 'own', kind, {'FLAGS': [flags]})
                        code, output, steps = kinds.execute(test, ctx)
                        self.assertEqual(code, expected, output)
                        if expected == 'UNRESOLVED':
                            self.assertEqual(steps, [])

    def test_c23_compatibility_selector_is_for_ycxx_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            path = repo / 'profile.accept.c'
            path.write_text('int value = VALUE;\n')
            compilers = {name: toolchain.Compiler(name, name, {'syntax'}, standard='c23')
                         for name in ('ycxx', 'gcc', 'clang')}
            for name, compiler in compilers.items():
                ctx = kinds.Ctx(repo, compiler, compilers, 'clang', repo / 'work', 15)
                for profile in ('clang', 'gcc', 'spec'):
                    with self.subTest(compiler=name, profile=profile):
                        flags = ['-pedantic-errors', f'-fcompat={profile}', '-DVALUE=7']
                        test = discover.Test('own/c23/profile.accept.c', path, 'own', 'accept',
                                             {'FLAGS': [' '.join(flags)]})
                        with mock.patch.object(kinds, 'run', return_value=Run(0, '', '', 0)) as run:
                            code, output, _ = kinds.execute(test, ctx)
                        self.assertEqual(code, 'PASS', output)
                        run.assert_called_once()
                        expected = flags if name == 'ycxx' else ['-pedantic-errors', '-DVALUE=7']
                        self.assertEqual(run.call_args.args[2], compiler.syntax(path, expected))

                # Filtering before validation could hide an unknown selector or
                # turn a misplaced selector into a valid -D argument pair.
                for flags in ('-fcompat=unknown -DVALUE=7', '-D -fcompat=clang VALUE=7'):
                    with self.subTest(compiler=name, flags=flags):
                        test = discover.Test('own/c23/profile.accept.c', path, 'own', 'accept',
                                             {'FLAGS': [flags]})
                        with mock.patch.object(kinds, 'run', return_value=Run(0, '', '', 0)) as run:
                            code, output, steps = kinds.execute(test, ctx)
                        self.assertEqual(code, 'UNRESOLVED', output)
                        self.assertEqual(steps, [])
                        run.assert_not_called()

    def test_c23_default_preprocessing_oracle_omits_compatibility_selector(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            path = repo / 'profile.pp.c'
            path.write_text('int value = VALUE;\n')
            compilers = {name: toolchain.Compiler(name, name, {'preprocess'}, standard='c23')
                         for name in ('ycxx', 'clang')}
            ctx = kinds.Ctx(repo, compilers['ycxx'], compilers, 'clang', repo / 'work', 15)
            for profile in ('clang', 'gcc', 'spec'):
                with self.subTest(profile=profile):
                    flags = ['-pedantic-errors', f'-fcompat={profile}', '-DVALUE=7']
                    test = discover.Test('own/c23/profile.pp.c', path, 'own', 'preprocess',
                                         {'FLAGS': [' '.join(flags)]})
                    with mock.patch.object(kinds, 'run', return_value=Run(0, 'int value = 7;\n', '', 0)) as run:
                        code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, 'PASS', output)
                    commands = [call.args[2] for call in run.call_args_list]
                    self.assertEqual(commands, [compilers['ycxx'].preprocess(path, flags),
                                                compilers['clang'].preprocess(path, ['-pedantic-errors', '-DVALUE=7'])])

    def test_c23_default_peer_preprocessing_compares_tokens(self):
        spaced = ('const char *s="a  b";\n', 'const char *s="a b";\n')
        equivalent = ('# 1 "one.c"\nint \\u00F8 = 1;\n', '# 2 "two.c" 1\nint ø=1;\n')
        cases = (('c', {}, spaced, 'FAIL'), ('c', {}, equivalent, 'PASS'),
                 ('c', {'PP-COMPARE': ['exact']}, equivalent, 'FAIL'),
                 ('cpp', {}, spaced, 'PASS'))
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            for suffix, directives, outputs, expected in cases:
                with self.subTest(suffix=suffix, directives=directives, expected=expected):
                    fixture = repo / f'case.pp.{suffix}'
                    test = discover.Test(f'own/{fixture.name}', fixture, 'own', 'preprocess', directives)
                    compilers = {name: toolchain.Compiler(name, name, {'preprocess'}, standard=test.standard)
                                 for name in ('ycxx', 'clang')}
                    ctx = kinds.Ctx(repo, compilers['ycxx'], compilers, 'clang', repo / 'work', 1)
                    results = [Run(0, stdout, '', 0) for stdout in outputs]
                    with mock.patch.object(kinds, 'preprocess_run', side_effect=results):
                        code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, expected, output)

    def test_c_driver_and_standard_for_each_operation(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {'YCXX_FEATURES': tmp + '/features'}):
            repo = Path(tmp)
            (repo / 'features').write_text('syntax\npreprocess\nrun\nc23-preprocess\n')
            with (mock.patch.object(toolchain, 'load_toolchains_env'),
                  mock.patch.object(toolchain, '_find', side_effect=lambda var, names: (var, '')),
                  mock.patch.object(toolchain, '_version', return_value='version')):
                c23 = toolchain.discover(repo, standard='c23')
                cxx = toolchain.discover(repo)
            for name, variable in (('gcc', 'YCXX_GCC'), ('clang', 'YCXX_CLANG'), ('ycxx', 'YCXX')):
                c = c23[name]
                with self.subTest(compiler=name):
                    self.assertEqual(c.syntax('case.c')[:3], [variable, '-std=c23', '-fsyntax-only'])
                    self.assertEqual(c.preprocess('case.c')[:3], [variable, '-std=c23', '-E'])
                    self.assertEqual(c.build('case.c', 'out')[:2], [variable, '-std=c23'])
            self.assertEqual(cxx['gcc'].syntax('case.cpp')[:3], ['YCXX_GXX', '-std=c++26', '-fsyntax-only'])
            compiler = c23['ycxx']
            self.assertFalse(compiler.lacks('preprocess'))
            self.assertFalse(compiler.lacks('c23-preprocess'))
            self.assertFalse(c23['clang'].lacks('c23-syntax'))
            self.assertIn('c23-run', compiler.lacks('run'))
            fixture = repo / 'constraint.reject.c'
            fixture.write_text('//! error\n')
            test = discover.Test('own/constraint.reject.c', fixture, 'own', 'reject')
            ctx = kinds.Ctx(repo, compiler, c23, 'clang', repo / 'work', 1)
            with mock.patch.object(kinds, 'run', side_effect=AssertionError('unsupported case invoked a compiler')):
                code, output, _ = kinds.execute(test, ctx)
            self.assertEqual(code, 'UNSUPPORTED')
            self.assertIn('c23-syntax', output)

    def test_c23_cross_target_runtime_requirements(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {'YCXX_FEATURES': tmp + '/features'}):
            repo = Path(tmp)
            (repo / 'features').write_text('c23-syntax\nc23-run wasm64-wasip1 wasm64-unknown\n')
            emulator = toolchain.normalize_emulator(('wasmtime',), 'wasm64-wasip1')
            with (mock.patch.object(toolchain, 'load_toolchains_env'),
                  mock.patch.object(toolchain, '_find', side_effect=lambda var, names: (var, '')),
                  mock.patch.object(toolchain, '_version', return_value='version')):
                hosted = toolchain.discover(repo, 'wasm64-wasi', '/wasi', emulator, standard='c23')
                bare = toolchain.discover(repo, 'wasm64-unknown-unknown', None, emulator, standard='c23')
                no_emulator = toolchain.discover(repo, 'wasm64-wasi', '/wasi', standard='c23')
            self.assertEqual(emulator, ('wasmtime', '-W', 'memory64=y', '--dir=.', '--'))
            self.assertEqual(hosted['clang'].syntax('case.c')[:4],
                             ['YCXX_CLANG', '-std=c23', '--target=wasm64-wasi', '--sysroot=/wasi'])
            self.assertFalse(hosted['gcc'].available)
            self.assertFalse(hosted['ycxx'].lacks('c23-run'))
            self.assertFalse(bare['ycxx'].lacks('c23-syntax'))
            self.assertIn('freestanding', bare['ycxx'].lacks('c23-run'))
            self.assertIn('freestanding', bare['clang'].lacks('c23-run'))
            self.assertIn('without an emulator', no_emulator['ycxx'].lacks('c23-run'))


class OpenMpExternalOracles(unittest.TestCase):
    def test_rejections_and_observations_are_distinct_from_passes(self):
        self.assertEqual(openmp_oracles.verdict(0, 'success', 'run'), 'pass')
        self.assertEqual(openmp_oracles.verdict(1, 'ct-error', 'compile'), 'rejected')
        self.assertEqual(openmp_oracles.verdict(0, 'ct-error', 'compile'), 'unexpected-accept')
        self.assertEqual(openmp_oracles.verdict(1, 'success', 'link'), 'link-fail')
        self.assertEqual(openmp_oracles.verdict(-11, 'ct-error', 'compile'), 'process-error')
        self.assertEqual(openmp_oracles.verdict(None, 'success', 'run'), 'timeout')

    def test_arb_stdout_policy_requires_the_reviewed_path_and_source(self):
        text = '\n'.join(('@@name: sample', '@@type: C', '@@operation: run', '@@expect: success', '@@version: omp_6.0'))
        cases = (
            (openmp_oracles.ARB_TRANSPARENT_TASK, openmp_oracles.ARB_TRANSPARENT_TASK_DIGEST, 'x = 1, y = 100\n'),
            (openmp_oracles.ARB_DISPATCH, openmp_oracles.ARB_DISPATCH_DIGEST,
             'in foo_variant1\nin foo\nin foo\nin foo_variant2\nin foo\nin foo_variant1\nin foo\n'),
        )
        for path, digest, output in cases:
            sources = [(path, digest, text), (path, 'other bytes', text), (path.with_name('other.c'), digest, text)]
            with self.subTest(path=path), mock.patch.object(openmp_oracles, 'checked_sources', return_value=sources):
                selected = openmp_oracles.arb_cases(Path('.'))
                self.assertEqual([case.expected_stdout for case in selected], [output, None, None])

    def test_arb_ignored_declaration_keeps_the_zero_compile_exit(self):
        path = openmp_oracles.ARB_RECORD_REDUCTION
        digest = openmp_oracles.ARB_RECORD_REDUCTION_DIGEST
        text = '\n'.join(('@@name: sample', '@@type: C++', '@@operation: compile', '@@expect: success', '@@version: omp_6.0'))
        sources = [(path, digest, text), (path, 'other bytes', text), (path.with_name('other.cpp'), digest, text)]
        with mock.patch.object(openmp_oracles, 'checked_sources', return_value=sources):
            selected = openmp_oracles.arb_cases(Path('.'))
        self.assertEqual([case.required_directive for case in selected], ['declare_reduction', None, None])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            report = root / 'report'
            report.mkdir()
            compiler = toolchain.Compiler('gcc', 'g++')
            for diagnostic, expected in (
                    ('warning: ignoring ‘#pragma omp declare_reduction’ [-Wunknown-pragmas]', 'directive-ignored'),
                    ('warning: ignoring ‘#pragma unrelated’ [-Wunknown-pragmas]', 'pass')):
                with self.subTest(expected=expected), mock.patch.object(
                        Transcript, 'run', return_value=Run(0, '', diagnostic, 0)) as run:
                    result = openmp_oracles.run_example(selected[0], root, compiler, 5, report, (), None)
                    self.assertIn('-Wunknown-pragmas', run.call_args.args[1])
                    self.assertEqual(result['verdict'], expected)
                    self.assertEqual(result['exit_status'], {'compile': 0})
                    self.assertEqual(result.get('ignored_directive'),
                                     'declare_reduction' if expected == 'directive-ignored' else None)

    def test_arb_stdout_replays_distinguish_wrong_output_and_process_failure(self):
        expected = 'x = 1, y = 100\n'
        wrong = 'x = 0, y = 100\n'
        positive = Run(0, expected, '', 0)
        negative = Run(0, wrong, '', 0)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'example.c'
            source.write_text('int main() { return 0; }\n')
            report = root / 'report'
            report.mkdir()
            example = openmp_oracles.Example(Path(source.name), '', 'C', 'run', 'success', '6.0', (), False,
                                            expected_stdout=expected)
            compiler = toolchain.Compiler('clang', 'clang++')
            for runs, outcome in (([positive] * 60, 'pass'),
                                  ([positive] * 31 + [negative] + [positive] * 28, 'output-mismatch'),
                                  ([negative, Run(None, '', '', 0)], 'timeout')):
                steps = [Run(0, '', '', 0)] * 2 + runs
                with self.subTest(outcome=outcome), mock.patch.object(Transcript, 'run', side_effect=steps) as run:
                    result = openmp_oracles.run_example(example, root, compiler, 5, report, (), None)
                    self.assertEqual(run.call_count, len(steps))
                    expected_caps = [str(cap) for cap in (1, 2, 8) for _ in range(20)]
                    settings = [call.kwargs['env'] for call in run.call_args_list[2:]]
                    self.assertEqual([env['OMP_THREAD_LIMIT'] for env in settings], expected_caps[:len(settings)])
                self.assertEqual(result['verdict'], outcome)
                checks = result['stdout_checks']
                self.assertEqual([status for cap in checks.values() for status in cap['exit_statuses']],
                                 [attempt.status for attempt in runs])
                if outcome == 'output-mismatch':
                    self.assertEqual([cap['matches'] for cap in checks.values()], [20, 19, 20])
                    self.assertEqual(result['exit_status']['run'], 0)
            steps = [Run(0, '', '', 0)] * 2 + [positive] * 20
            with mock.patch.object(Transcript, 'run', side_effect=steps) as run:
                result = openmp_oracles.run_example(example, root, compiler, 5, report, (), None, thread_limit=2)
                self.assertEqual(run.call_count, len(steps))
                settings = [call.kwargs['env'] for call in run.call_args_list[2:]]
                self.assertTrue(all(env['OMP_THREAD_LIMIT'] == env['OMP_NUM_THREADS'] == '2' for env in settings))
            self.assertEqual(result['verdict'], 'pass')
            self.assertEqual(result['stdout_checks'], {2: {'matches': 20, 'exit_statuses': [0] * 20}})

    def test_explicit_thread_limit_keeps_case_settings_and_can_lower_a_safety_cap(self):
        example = openmp_oracles.Example(Path('example.c'), '', 'C', 'run', 'success', '6.1',
                                         ('OMP_NUM_THREADS=2,4 OMP_THREAD_LIMIT=8',), False)
        with mock.patch.dict(os.environ, {'OMP_THREAD_LIMIT': '126', 'KMP_HW_SUBSET': '1c'}):
            uncapped = openmp_oracles.environment(example)
            self.assertEqual(uncapped['OMP_THREAD_LIMIT'], '8')
            self.assertNotIn('KMP_HW_SUBSET', uncapped)
            for requested, effective in ((1, '1'), (2, '2'), (16, '8')):
                with self.subTest(requested=requested):
                    settings = openmp_oracles.environment(example, requested)
                    self.assertEqual(settings['OMP_THREAD_LIMIT'], effective)
                    self.assertEqual(settings['OMP_NUM_THREADS'], '2,4')

    def test_vv_host_logging_probe_stays_separate_from_device_tests(self):
        host = Path('tests/5.1/env_var/test_omp_places_env_numa_domains.c')
        device = host.with_name('device.c')
        sources = [(host, 'host hash', 'int main() { OMPVV_TEST_OFFLOADING; }'),
                   (device, 'device hash', 'int main() { OMPVV_TEST_AND_SET_OFFLOADING(flag); }'),
                   (openmp_oracles.VV_LINKED_DEVICE_DRIVER, 'driver hash', 'int main() { OMPVV_TEST_OFFLOADING; }')]
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(openmp_oracles, 'checked_sources',
                                                                     return_value=sources):
            root = Path(tmp)
            disabled = {case.path: case.deferred for case in openmp_oracles.vv_cases(root)}
            cases = openmp_oracles.vv_cases(root, include_host_probes=True)
            enabled = {case.path: case.deferred for case in cases}
            self.assertEqual(disabled, {host: 'host-with-offload-probe', device: 'device-lane',
                                        openmp_oracles.VV_LINKED_DEVICE_DRIVER: 'device-lane'})
            self.assertEqual(enabled, disabled | {host: ''})
            self.assertEqual(openmp_oracles.environment(cases[0])['OMP_PLACES'], 'numa_domains')

    def test_vv_scheduling_policy_is_limited_to_the_reviewed_sources(self):
        text = 'int main() {}'
        for path, digest, expected_env in (
                (openmp_oracles.VV_TASKLOOP_IF, openmp_oracles.VV_TASKLOOP_IF_DIGEST,
                 ('OMP_THREAD_LIMIT=8', 'OMP_DYNAMIC=FALSE')),
                (openmp_oracles.VV_TRANSPARENT_IMPEX, openmp_oracles.VV_TRANSPARENT_IMPEX_DIGEST, ()),
                (openmp_oracles.VV_TRANSPARENT_EXPORT, openmp_oracles.VV_TRANSPARENT_EXPORT_DIGEST, ())):
            sources = [(path, digest, text), (path, 'other bytes', text), (path.with_name('other.c'), digest, text)]
            with self.subTest(path=path), mock.patch.object(openmp_oracles, 'checked_sources', return_value=sources):
                matched, other_digest, other_path = openmp_oracles.vv_cases(Path('.'))
                self.assertTrue(matched.scheduler_dependent)
                self.assertFalse(other_digest.scheduler_dependent)
                self.assertFalse(other_path.scheduler_dependent)
                self.assertEqual(matched.env, expected_env)
        importing_case = Path('tests/6.0/task/test_task_transparent_import.c')
        importing_digest = '06039c656a4db748e32f23eec773ac6ce5e3af973fdd74aa08770c47ddfb7431'
        with mock.patch.object(openmp_oracles, 'checked_sources', return_value=[(importing_case, importing_digest, text)]):
            (case,) = openmp_oracles.vv_cases(Path('.'))
        self.assertFalse(case.scheduler_dependent)

    def test_vv_scheduler_replays_keep_raw_exit_statuses_and_process_errors(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'example.c'
            source.write_text('int main() { return 0; }\n')
            report = root / 'report'
            report.mkdir()
            example = openmp_oracles.Example(Path(source.name), '', 'C', 'run', 'success', '4.5', (), False,
                                            scheduler_dependent=True)
            compiler = toolchain.Compiler('gcc', 'g++')
            for statuses, verdict, attempts in (
                    ((0, 0, 0, 1, 0, 1, 0), 'scheduler-dependent', [0, 1, 0, 1, 0]),
                    ((0, 0, 1, 1, 1, 1, 1), 'scheduler-dependent', [1, 1, 1, 1, 1]),
                    ((0, 0, 0, -11), 'process-error', [0, -11]),
                    ((0, 0, None), 'timeout', [None]),
                    ((0, 1), 'link-fail', None),
                    ((1,), 'compile-fail', None)):
                with self.subTest(statuses=statuses), mock.patch.object(
                        Transcript, 'run', side_effect=[Run(status, '', '', 0) for status in statuses]) as run:
                    result = openmp_oracles.run_example(example, root, compiler, 5, report, (), None)
                    self.assertEqual(run.call_count, len(statuses))
                self.assertEqual(result['verdict'], verdict)
                self.assertEqual(result.get('run_exit_statuses'), attempts)

    def test_baseline_retains_completed_cases_from_the_same_sources(self):
        with tempfile.TemporaryDirectory() as tmp:
            baseline = Path(tmp) / 'baseline.json'
            cases = [openmp_oracles.Example(Path(name), 'hash', 'C++', 'run', 'success', '6.1', (), False)
                     for name in ('first.cpp', 'conditional.cpp', 'observed.cpp')]
            rows = [{'path': name, 'sha256': 'hash', 'compilers': {'ycxx': {'verdict': outcome}}}
                    for name, outcome in (('first.cpp', 'pass'), ('conditional.cpp', 'conditional-pass'),
                                          ('observed.cpp', 'scheduler-dependent'))]
            baseline.write_text(json.dumps({'suite': 'arb', 'upstream_pin': 'pin', 'examples': rows}))
            self.assertEqual(openmp_oracles.baseline_passes(baseline, 'arb', 'pin', cases), {'first.cpp', 'observed.cpp'})
            selected = openmp_oracles.select_cases(cases, ['conditional.cpp', 'conditional.cpp'])
            self.assertEqual(selected, cases[1:2])
            self.assertEqual(openmp_oracles.baseline_passes(baseline, 'arb', 'pin', cases, selected), set())
            with self.assertRaisesRegex(ValueError, 'different ycxx compatibility mode'):
                openmp_oracles.baseline_passes(baseline, 'arb', 'pin', cases, compatibility='gcc')
            with self.assertRaisesRegex(ValueError, 'different OpenMP thread limit'):
                openmp_oracles.baseline_passes(baseline, 'arb', 'pin', cases, thread_limit=2)
            with self.assertRaisesRegex(ValueError, 'unknown OpenMP case paths: missing.cpp'):
                openmp_oracles.select_cases(cases, ['missing.cpp'])
            with self.assertRaisesRegex(ValueError, 'different OpenMP example sources'):
                openmp_oracles.baseline_passes(baseline, 'arb', 'pin', cases[:1])

    def test_unspecified_example_preserves_source_bytes_and_records_build_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'example.c'
            source.write_bytes(b'int main() { return 0; }\n')
            report = root / 'report'
            report.mkdir()
            example = openmp_oracles.Example(Path(source.name), '', 'C', 'run', 'unspecified', '6.1', (), False)
            compiler = toolchain.Compiler('gcc', 'g++')
            commands = []

            def command(phase, args, **kwargs):
                commands.append(phase)
                if phase == 'compile':
                    adapted = Path(args[-3])
                    self.assertEqual(adapted.suffix, '.cpp')
                    self.assertEqual(adapted.read_bytes(), source.read_bytes())
                return Run(0, '', '', 0)

            with mock.patch.object(Transcript, 'run', side_effect=command):
                result = openmp_oracles.run_example(example, root, compiler, 5, report, (), None)
            self.assertEqual(commands, ['compile', 'link'])
            self.assertEqual(result['verdict'], 'observed')
            self.assertEqual(result['exit_status'], {'compile': 0, 'link': 0})


class NamedRuntimeChecks(unittest.TestCase):
    def test_execution_reports_checks_blocked_by_a_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'group.run.cpp'
            test = discover.Test('own/group.run.cpp', path, 'own', 'run', {'CHECKS': ['first second']})
            cut = mock.Mock(name='compiler')
            cut.name, cut.xfail = 'ycxx', {}
            ctx = kinds.Ctx(REPO, cut, {}, 'clang', Path(tmp) / 'work', 60)
            results = {}
            with mock.patch.object(kinds, 'run_run', side_effect=kinds.Failed('did not compile')):
                code, output, _ = kinds.execute(test, ctx, named_results=results)
            self.assertEqual(code, 'FAIL')
            self.assertEqual(results, {'first': 'NOTRUN', 'second': 'NOTRUN'})
            self.assertIn('YCXX-CHECK second NOTRUN', output)

    def test_reported_checks_are_independent_of_stdout(self):
        test = discover.Test('own/group.run.cpp', Path('own/group.run.cpp'), 'own', 'run',
                             {'CHECKS': ['first second'], 'STDOUT': ['normal output']})
        results = {}
        kinds.verify_run(test, Transcript(), 0,
                         'YCXX-CHECK first PASS\nnormal output\nYCXX-CHECK second PASS\n', results)
        self.assertEqual(results, {'first': 'PASS', 'second': 'PASS'})
        with self.assertRaisesRegex(kinds.Failed, 'named checks failed: second'):
            kinds.verify_run(test, Transcript(), 0,
                             'YCXX-CHECK first PASS\nnormal output\nYCXX-CHECK second FAIL\n', results)
        self.assertEqual(results, {'first': 'PASS', 'second': 'FAIL'})

    def test_missing_duplicate_and_unknown_results_fail_closed(self):
        test = discover.Test('own/group.run.cpp', Path('own/group.run.cpp'), 'own', 'run',
                             {'CHECKS': ['first second']})
        for output, error in (
                ('YCXX-CHECK first PASS\n', 'missing named checks: second'),
                ('YCXX-CHECK first PASS\nYCXX-CHECK first FAIL\n', 'repeated named check'),
                ('YCXX-CHECK extra PASS\n', 'invalid or repeated named check')):
            with self.subTest(output=output), self.assertRaisesRegex(kinds.Unresolved, error):
                kinds.verify_run(test, Transcript(), 0, output)
        results = {}
        with self.assertRaises(kinds.Failed):
            kinds.verify_run(test, Transcript(), 1, 'YCXX-CHECK first FAIL\n', results)
        self.assertEqual(results, {'first': 'FAIL'})

    def test_stdout_groups_preserve_later_results_and_extra_lines_fail(self):
        test = discover.Test('own/group.run.cpp', Path('own/group.run.cpp'), 'own', 'run',
                             {'STDOUT-CHECKS': ['phase-one*2 phase-two'], 'STDOUT': ['a', 'b', 'c']})
        results = {}
        with self.assertRaisesRegex(kinds.Failed, 'named checks failed: phase-one'):
            kinds.verify_run(test, Transcript(), 0, 'a\nwrong\nc\n', results)
        self.assertEqual(results, {'phase-one': 'FAIL', 'phase-two': 'PASS'})
        with self.assertRaisesRegex(kinds.Failed, 'stdout differs'):
            kinds.verify_run(test, Transcript(), 0, 'a\nb\nc\nextra\n')
        test.directives['STDOUT-CHECKS'] = ['phase-one phase-two']
        with self.assertRaisesRegex(kinds.Unresolved, 'line counts'):
            kinds.verify_run(test, Transcript(), 0, 'a\nb\nc\n')

    def test_host_specific_checks_and_expected_failures_keep_other_results(self):
        test = discover.Test('own/group.run.cpp', Path('own/group.run.cpp'), 'own', 'run', {
            'CHECKS': ['common aligned@x86_64'],
            'CHECK-XFAIL': ['aligned ycxx@linux-x86_64 #2712 alignment gap'],
        })
        results = {}
        common = 'YCXX-CHECK common PASS\n'
        kinds.verify_run(test, Transcript(), 0, common, results, host='darwin-arm64')
        self.assertEqual(results, {'common': 'PASS'})
        kinds.verify_run(test, Transcript(), 1, common + 'YCXX-CHECK aligned FAIL\n',
                         results, host='linux-x86_64')
        self.assertEqual(results, {'common': 'PASS', 'aligned': 'XFAIL'})
        with self.assertRaisesRegex(kinds.Failed, 'named checks unexpectedly passed: aligned'):
            kinds.verify_run(test, Transcript(), 0, common + 'YCXX-CHECK aligned PASS\n',
                             results, host='linux-x86_64')
        self.assertEqual(results['aligned'], 'XPASS')
        with self.assertRaisesRegex(kinds.Unresolved, 'missing named checks: aligned'):
            kinds.verify_run(test, Transcript(), 1, common, host='linux-x86_64')
        with self.assertRaisesRegex(kinds.Failed, 'exit status 2'):
            kinds.verify_run(test, Transcript(), 2, common + 'YCXX-CHECK aligned FAIL\n', host='linux-x86_64')

    def test_exit_check_observes_termination_independently(self):
        test = discover.Test('own/group.run.cpp', Path('own/group.run.cpp'), 'own', 'run', {
            'CHECKS': ['matched terminates'], 'EXIT-CHECK': ['terminates'], 'EXIT': ['42'],
        })
        results = {}
        printed = 'YCXX-CHECK matched PASS\n'
        kinds.verify_run(test, Transcript(), 42, printed, results)
        self.assertEqual(results, {'matched': 'PASS', 'terminates': 'PASS'})
        with self.assertRaisesRegex(kinds.Failed, 'named checks failed: terminates'):
            kinds.verify_run(test, Transcript(), 2, printed, results)
        self.assertEqual(results, {'matched': 'PASS', 'terminates': 'FAIL'})
        with self.assertRaisesRegex(kinds.Unresolved, 'repeated named check'):
            kinds.verify_run(test, Transcript(), 42, printed + 'YCXX-CHECK terminates PASS\n')


class PeerObjects(unittest.TestCase):
    def test_c23_companions_link_with_cut_and_select_consumers(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            tests = repo / 'tests'
            suite = tests / 'own/c23/abi'
            suite.mkdir(parents=True)
            names = ('sibling.c', 'sibling.cpp', 'other.C')
            for name in names:
                (suite / name).touch()
            path = suite / 'caller.run.c'
            path.write_text('// FLAGS: -O1\n// PEER-WITH: clang\n' + ''.join(f'// PEER: {n}\n' for n in names))
            (suite / 'second.run.c').write_text('// PEER: sibling.c\n')
            (suite / 'unrelated.run.c').touch()
            tests_found = discover.discover(tests)
            first, second, _ = tests_found
            for name in names:
                with self.subTest(companion=name):
                    selected, _ = state.affected([f'tests/own/c23/abi/{name}'], tests_found)
                    self.assertEqual(selected, [first, second] if name == 'sibling.c' else [first])
            selected, _ = state.affected(['tests/own/c23/abi/sibling.c', 'tests/own/c23/abi/sibling.cpp'], tests_found)
            self.assertEqual(selected, [first, second])

            target = ['--target=aarch64-linux-gnu', '--sysroot=/example/sysroot']
            clang = toolchain.Compiler('clang', 'clang-23', {'run'}, target_flags=target, standard='c23')
            cut = toolchain.Compiler('ycxx', 'ycxx-stub', {'run'}, target_flags=target, standard='c23')
            ctx = kinds.Ctx(repo, cut, {'clang': clang, 'ycxx': cut}, 'clang', repo / 'work', 60)
            with mock.patch.object(kinds, 'run', return_value=Run(0, '', '', 0)) as run:
                code, output, _ = kinds.execute(first, ctx)
            self.assertEqual(code, 'PASS', output)
            self.assertEqual(run.call_count, len(names) + 2)
            commands = [call.args[2] for call in run.call_args_list]
            objects = [cmd[-1] for cmd in commands[:-2]]
            self.assertEqual(len(set(objects)), len(names))
            work = ctx.work / first.id
            self.assertTrue(all(Path(obj).parent == work for obj in objects))
            for index, name in enumerate(names):
                language = ['-x', 'c', '-std=c23'] if name.endswith('.c') else ['-std=c++26']
                self.assertEqual(run.call_args_list[index].kwargs['cwd'], suite)
                self.assertEqual(commands[index], [clang.exe, *language, *target, '-fno-exceptions',
                                                   '-c', name, '-o', objects[index]])
            executable = work / 'ycxx.out'
            self.assertEqual(commands[-2], cut.build(path, executable, ['-O1', *objects]))
            self.assertEqual(commands[-1], [executable])

    def test_invalid_c23_companions_never_invoke_a_compiler(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            suite = repo / 'tests/own/c23/abi'
            suite.mkdir(parents=True)
            for name in ('valid.c', '-option.c', '@response.cpp', 'other.h', '../outside.c'):
                (suite / name).touch()
            (suite / 'directory.c').mkdir()
            (suite / 'linked.c').symlink_to(suite / 'valid.c')
            (suite / 'escaped.c').symlink_to(suite.parent / 'outside.c')
            clang = toolchain.Compiler('clang', 'clang-23', {'run', 'syntax', 'preprocess'}, standard='c23')
            ctx = kinds.Ctx(repo, clang, {'clang': clang}, 'clang', repo / 'work', 60)
            invalid = ('../outside.c', str(suite / 'valid.c'), 'linked.c', 'escaped.c',
                       '-option.c', '@response.cpp', 'missing.cpp', 'other.h', 'bad.run.c', 'directory.c', '')
            cases = [('run', f'// PEER: valid.c\n// PEER: {name}\n') for name in invalid]
            cases += [(kind, '// PEER: valid.c\n') for kind in ('accept', 'reject', 'pp')]
            cases += [('run', '// PEER-WITH: clang\n'),
                      ('run', '// PEER: valid.c\n// PEER-WITH: clang\n// PEER-WITH: clang\n'),
                      ('run', '// REQUIRES: unavailable\n// PEER: missing.cpp\n')]
            for kind, directives in cases:
                with self.subTest(kind=kind, directives=directives):
                    path = suite / f'bad.{kind}.c'
                    path.write_text(directives + 'int main(void) { return 0; }\n')
                    test, = discover.discover(repo / 'tests')
                    with mock.patch.object(Transcript, 'run', return_value=Run(0, '', '', 0)) as run:
                        code, output, steps = kinds.execute(test, ctx)
                    path.unlink()
                    run.assert_not_called()
                    self.assertEqual(code, 'UNRESOLVED', output)
                    self.assertIn('PEER', output)
                    self.assertEqual(steps, [])

    def test_c23_main_calls_same_stem_c_and_cpp_peers(self):
        compilers = toolchain.discover(REPO, standard='c23')
        if why := compilers['clang'].lacks('run'):
            self.skipTest(why)
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            suite = repo / 'tests/own/c23/abi'
            suite.mkdir(parents=True)
            (suite / 'sibling.c').write_text(
                '#if defined(__cplusplus) || !defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L\n'
                '#error expected C23\n#endif\n'
                'int from_c(int n) { return n + 2; }\n')
            (suite / 'sibling.cpp').write_text(
                'static_assert(__cplusplus > 202302L);\n'
                'extern "C" int from_cpp(int n) { return n * 4; }\n')
            (suite / 'caller.run.c').write_text(
                '// PEER: sibling.c\n// PEER: sibling.cpp\n// EXIT: 42\n'
                '#if defined(__cplusplus) || !defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L\n'
                '#error expected C23\n#endif\n'
                'int from_c(int);\nint from_cpp(int);\n'
                'int main(void) { return from_c(from_cpp(10)); }\n')
            test, = discover.discover(repo / 'tests')
            for name in toolchain.ORACLES:
                with self.subTest(cut=name):
                    cut = compilers[name]
                    if why := cut.lacks('run'):
                        self.skipTest(why)
                    ctx = kinds.Ctx(repo, cut, compilers, 'clang', repo / 'work', 120)
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, 'PASS', output)

    def test_mixed_companions_keep_target_and_link_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            path = work / 'caller.run.cpp'
            names = ['peer.c', 'peer.C', 'peer.cpp']
            test = discover.Test('own/caller.run.cpp', path, 'own', 'run', {'PEER': names})
            target = ['--target=aarch64-linux-gnu', '--sysroot=/example/sysroot']
            clang = toolchain.Compiler('clang', 'pinned-clang++', features={'run'}, target_flags=target)
            ctx = kinds.Ctx(REPO, clang, {'clang': clang}, 'clang', work, 60)
            tr = Transcript()
            with (mock.patch.object(tr, 'run', return_value=Run(0, '', '', 0)) as compile_peer,
                  mock.patch.object(kinds, 'build_and_run', return_value=(True, 0, '')) as link):
                kinds.run_run(test, ctx, tr, ['-O1'], 60, work, {})
            commands = [call.args[1] for call in compile_peer.call_args_list]
            objects = [command[-1] for command in commands]
            self.assertEqual(len(set(objects)), len(names))
            self.assertTrue(all(Path(obj).parent == work for obj in objects))
            self.assertEqual(link.call_args.args[4], ['-O1', *objects])
            expected = (['-x', 'c', '-std=c23'], ['-std=c++26'], ['-std=c++26'])
            for call, command, name, flags, obj in zip(compile_peer.call_args_list, commands, names, expected, objects):
                self.assertEqual(call.kwargs['cwd'], path.parent)
                self.assertEqual(command, [clang.exe, *flags, *target, '-fno-exceptions', '-c', name, '-o', obj])

    def test_apple_clang_keeps_its_driver_for_both_languages(self):
        work = Path('/test-work')
        test = discover.Test('own/caller.run.cpp', Path('/tests/caller.run.cpp'), 'own', 'run',
                             {'PEER': ['peer.c', 'peer.C'], 'PEER-WITH': ['apple-clang']})
        ctx = kinds.Ctx(REPO, None, {}, 'clang', work, 60)
        tr = Transcript()
        apple = '/example/xcode/clang++'
        xcrun = subprocess.CompletedProcess(['xcrun'], 0, apple + '\n')
        with (mock.patch.object(kinds.sys, 'platform', 'darwin'),
              mock.patch.object(kinds.subprocess, 'run', return_value=xcrun) as find,
              mock.patch.object(tr, 'run', return_value=Run(0, '', '', 0)) as compile_peer):
            kinds.peer_objects(test, ctx, tr, 60, work)
        self.assertEqual(find.call_args.args[0], ['xcrun', '--find', 'clang++'])
        commands = [call.args[1] for call in compile_peer.call_args_list]
        self.assertEqual([cmd[:-2] for cmd in commands],
                         [[apple, '-x', 'c', '-std=c23', '-fno-exceptions', '-c', 'peer.c'],
                          [apple, '-std=c++26', '-fno-exceptions', '-c', 'peer.C']])


class Fixtures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.compilers = toolchain.discover(REPO)
        cut = next((c for n, c in cls.compilers.items() if n in toolchain.ORACLES and c.available), None)
        if cut is None:
            raise unittest.SkipTest('neither Clang 23 nor GCC 16 found')
        cls.tmp = tempfile.TemporaryDirectory()
        # Generous, as in #145: a timeout only guards a hang, and a loaded machine must not turn a
        # fixture's expected outcome into TIMEOUT (own/timeout.run.cpp sets its own).
        cls.ctx = kinds.Ctx(REPO, cut, cls.compilers, 'clang', Path(cls.tmp.name), 120)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_fixtures(self):
        tests = discover.discover(FIXTURES)
        self.assertGreater(len(tests), 10)
        for t in tests:
            want = re.search(r'FIXTURE: (\w+)', t.path.read_text())[1]
            needs_both = t.kind == 'diff' or t.one('ORACLE') == 'gcc'
            if needs_both and not all(self.compilers[o].available for o in toolchain.ORACLES):
                continue
            with self.subTest(t.id):
                code, output, _ = kinds.execute(t, self.ctx)
                self.assertEqual(code, want, output)

    def test_c23_and_cxx26_peer_sources_link_together(self):
        clang = self.compilers['clang']
        if why := clang.lacks('run'):
            self.skipTest(why)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            suite = root / 'own'
            suite.mkdir()
            (suite / 'bridge.c').write_text(
                '#if defined(__cplusplus) || !defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L\n'
                '#error the peer needs C23\n'
                '#endif\n'
                'int native_c(void) { return 29; }\n')
            (suite / 'bridge.cpp').write_text(
                'static_assert(__cplusplus > 202302L);\n'
                'int native_cpp() { return 13; }\n')
            (suite / 'caller.run.cpp').write_text(
                '// PEER: bridge.c\n// PEER: bridge.cpp\n// EXIT: 42\n'
                'extern "C" int native_c(void);\nint native_cpp();\n'
                'int main() { return native_c() + native_cpp(); }\n')
            test, = discover.discover(root)
            code, output, _ = kinds.execute(test, self.ctx)
            self.assertEqual(code, 'PASS', output)

    def test_draft_parts_compile_independently(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.reject.cpp'
            first = chapter / 'example.part-1.cpp'
            second = chapter / 'example.part-2.cpp'
            first.write_text('int repeated;\n')
            second.write_text('int repeated;\n#error expected //! error\n')
            manifest = f'// DRAFT-PART: {first.name}\n// DRAFT-PART: {second.name}\n'
            primary.write_text(manifest)

            def check(want):
                test, = discover.discover(root)
                code, output, _ = kinds.execute(test, self.ctx)
                self.assertEqual(code, want, output)
                return output

            output = check('PASS')
            self.assertIn(first.name, output)
            self.assertIn(second.name, output)
            second.write_text('int repeated;\n//! error\n')
            check('FAIL')
            second.write_text('int repeated;\n')
            check('UNRESOLVED')
            manifest_test = primary.rename(chapter / 'example.accept.cpp')
            check('PASS')
            manifest_test.write_text(manifest + f'// DRAFT-PART: {second.name}\n')
            self.assertIn('duplicate DRAFT-PART', check('UNRESOLVED'))
            manifest_test.write_text('// DRAFT-PART: ../outside.cpp\n')
            self.assertIn('DRAFT-PART', check('UNRESOLVED'))

    def test_draft_units_check_dependencies_runtime_and_diagnostics(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.run.cpp'
            provider = '// DRAFT-UNIT: provider.cpp Fixture\n'
            importer = '// DRAFT-UNIT: importer.cpp\n'
            (chapter / 'provider.cpp').write_text('export module Fixture;\nexport int value() { return 7; }\n')
            consumer = chapter / 'importer.cpp'
            for name in (*toolchain.ORACLES, 'ycxx'):
                compiler = self.compilers[name]
                if not compiler.available:
                    continue
                ctx = kinds.Ctx(REPO, compiler, self.compilers, 'clang', self.ctx.work, self.ctx.timeout)

                def check(want, report_details=None):
                    test, = discover.discover(root)
                    code, output, _ = kinds.execute(test, ctx, report_details=report_details)
                    self.assertEqual(code, want, output)
                    return output

                with self.subTest(compiler=name):
                    consumer.write_text('import Fixture;\nint main() { return value(); }\n')
                    primary.write_text(provider + importer + '// EXIT: 7\n')
                    test, = discover.discover(root)
                    self.assertEqual(state.affected(['tests/draft/provider.cpp'], [test])[0], [test])
                    self.assertIn('exit status 7, expected 7', check('PASS'))
                    primary.write_text(importer + provider + '// EXIT: 7\n')
                    check('FAIL')
                    primary.write_text(provider + importer + '// EXIT: 0\n')
                    self.assertIn('exit status 7, expected 0', check('FAIL'))
                    reject = primary.rename(chapter / 'example.reject.cpp')
                    reject.write_text(provider + importer)
                    consumer.write_text('import Fixture;\nint x = missing; //! error\n')
                    check('PASS')
                    consumer.write_text('import Fixture; //! error\nint x = missing;\n')
                    self.assertIn('unexpected error', check('FAIL'))
                    reject.rename(primary)
                    if name == 'ycxx':
                        accepted = primary.rename(chapter / 'example.accept.cpp')
                        accepted.write_text(provider + importer)
                        (chapter / 'provider.cpp').write_text(
                            'export module Fixture;\nexport inline int value() { return 7; }\n')
                        consumer.write_text('int unrelated;\n')
                        self.assertIn('precompile provider.cpp: exit 1', check('PASS'))
                        consumer.write_text('int unrelated = missing;\n')
                        refusals = (
                            'precompiling requires an import-free primary module interface with supported exports',
                            'precompiling requires a primary module interface with supported exports and compiled dependencies',
                        )
                        real_run = kinds.run
                        for refusal in refusals:
                            with self.subTest(refusal=refusal):
                                details = {}

                                def run_with_refusal(transcript, step, *args, **kwargs):
                                    result = real_run(transcript, step, *args, **kwargs)
                                    if step == 'precompile provider.cpp':
                                        actual = [message for message in refusals if message in result.stderr]
                                        self.assertEqual(len(actual), 1, result.stderr)
                                        result.stderr = result.stderr.replace(actual[0], refusal)
                                        # Exercise removal of a diagnostic fingerprint for either supported refusal.
                                        transcript.first_error = 'native interface projection unavailable'
                                    return result

                                with mock.patch('tests.driver.kinds.run', side_effect=run_with_refusal):
                                    check('FAIL', report_details=details)
                                self.assertIn("use of undeclared identifier 'missing'", details['first_error'])

    def test_draft_units_allow_acceptance_where_another_compiler_rejects(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            (chapter / 'example.reject.cpp').write_text('// DRAFT-UNIT: unit.cpp\n')
            unit = chapter / 'unit.cpp'
            unit.write_text('#ifdef __clang__\nint value = missing; //! error[clang]\n#endif\n')
            test, = discover.discover(root)
            for name in toolchain.ORACLES:
                compiler = self.compilers[name]
                if not compiler.available:
                    continue
                with self.subTest(compiler=name):
                    ctx = kinds.Ctx(REPO, compiler, self.compilers, 'clang', self.ctx.work, self.ctx.timeout)
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, 'PASS', output)
            unit.write_text('int value = 42;\n')
            for name in toolchain.ORACLES:
                compiler = self.compilers[name]
                if compiler.available:
                    ctx = kinds.Ctx(REPO, compiler, self.compilers, 'clang', self.ctx.work, self.ctx.timeout)
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, 'UNRESOLVED', output)
                    self.assertIn('error markers must agree', output)

    def test_draft_units_track_textual_headers_and_build_header_units(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.run.cpp'
            header = '// DRAFT-UNIT: imported.h @header\n'
            consumer = '// DRAFT-UNIT: consumer.cpp\n'
            source = chapter / 'consumer.cpp'
            (chapter / 'imported.h').write_text('inline constexpr int imported = 7;\n')
            (chapter / 'textual.h').write_text('#error expected textual error //! error\n')
            for name in toolchain.ORACLES:
                compiler = self.compilers[name]
                if not compiler.available:
                    continue
                ctx = kinds.Ctx(REPO, compiler, self.compilers, 'clang', self.ctx.work, self.ctx.timeout)

                def check(want):
                    test, = discover.discover(root)
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, want, output)
                    return test

                with self.subTest(compiler=name):
                    source.write_text('import "imported.h";\nint main() { return imported; }\n')
                    primary.write_text(header + consumer + '// EXIT: 7\n')
                    test = check('PASS')
                    self.assertEqual(state.affected(['tests/draft/imported.h'], [test])[0], [test])
                    primary.write_text(consumer + header + '// EXIT: 7\n')
                    check('FAIL')
                    reject = primary.rename(chapter / 'example.reject.cpp')
                    reject.write_text('// DRAFT-UNIT: textual.h @include\n' + consumer)
                    source.write_text('#include "textual.h"\n')
                    test = check('PASS')
                    self.assertEqual(state.affected(['tests/draft/textual.h'], [test])[0], [test])
                    reject.rename(primary)

    def test_ordered_preprocessing_validates_provider_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.pp.cpp'
            (chapter / 'imported.h').write_text('#define VALUE 7\n')
            (chapter / 'consumer.cpp').write_text('import "./imported.h";\nint x = VALUE;\n'
                                                  '// PP-EXPECT: import "./imported.h"; int x = 7;\n')
            header = '// DRAFT-UNIT: imported.h @header\n'
            source = '// DRAFT-UNIT: consumer.cpp\n'
            steps = '// PP-MODULES:\n// DRAFT-PP-IMPORTS: consumer.cpp imported.h\n'
            for manifest, error in (
                    (header + source + steps, ''),
                    (source + header + steps, 'needs a unique source and earlier providers'),
                    (header + source + steps + '// PP-EXPECT[clang]: ignored\n', 'companion needs its own'),
                    ('// PP-EXPECT[clang]: ignored\n', 'needs a default PP-EXPECT')):
                primary.write_text(manifest)
                test, = discover.discover(root)
                code, output, _ = kinds.execute(test, self.ctx)
                self.assertEqual(code, 'UNRESOLVED' if error else 'PASS', output)
                if error:
                    self.assertIn(error, output)

            primary.write_text(header + source + steps)
            (chapter / 'imported.h').write_text('// PP-EXPECT[clang]: ignored\n')
            test, = discover.discover(root)
            code, output, _ = kinds.execute(test, self.ctx)
            self.assertEqual(code, 'UNRESOLVED', output)
            self.assertIn('an oracle PP-EXPECT needs a default PP-EXPECT', output)

    def test_draft_units_locate_deferred_errors_in_the_provider(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()  # the driver names resolved paths: macOS's /var is /private/var
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.reject.cpp'
            provider = chapter / 'provider.cpp'
            importer = chapter / 'importer.cpp'
            units = '// DRAFT-UNIT: provider.cpp Fixture\n// DRAFT-UNIT: importer.cpp\n'
            deferred = '// DRAFT-DIAGNOSTICS: importer.cpp provider.cpp\n'
            source = 'export module Fixture;\nexport template<class T> void call(T t) { t.missing(); }'
            for name in toolchain.ORACLES:
                compiler = self.compilers[name]
                if not compiler.available:
                    continue
                ctx = kinds.Ctx(REPO, compiler, self.compilers, 'clang', self.ctx.work, self.ctx.timeout)

                def check(want):
                    test, = discover.discover(root)
                    code, output, _ = kinds.execute(test, ctx)
                    self.assertEqual(code, want, output)
                    return output

                with self.subTest(compiler=name):
                    primary.write_text(units + deferred)
                    provider.write_text(source + ' //! error\n')
                    importer.write_text('import Fixture;\nvoid use() { call(0); }\n')
                    output = check('PASS')
                    self.assertIn('0 error location(s) expected, 0 error(s) reported', output)
                    self.assertIn('1 error location(s) expected, 1 error(s) reported', output)

                    provider.write_text(source + '\n//! error\n')
                    output = check('FAIL')
                    self.assertIn(f'expected an error at {provider}:3', output)
                    self.assertIn(f'unexpected error at {provider}:2', output)

                    provider.write_text(source + ' //! error\n')
                    importer.write_text('import Fixture;\nint x = missing;\n')
                    output = check('FAIL')
                    self.assertIn(f'expected an error at {provider}:2', output)
                    self.assertIn(f'unexpected error at {importer}:2', output)

                    provider.write_text('export module Fixture;\nint x = missing; //! error\n')
                    self.assertIn(f'provider.cpp: unexpected error at {provider}:2', check('FAIL'))

                    primary.write_text(units + '// DRAFT-DIAGNOSTICS: provider.cpp importer.cpp\n')
                    self.assertIn('an earlier DRAFT-UNIT', check('UNRESOLVED'))
                    primary.write_text(units + deferred + deferred)
                    self.assertIn('more than one step', check('UNRESOLVED'))
                    primary.write_text(deferred)
                    self.assertIn('needs an ordered reject test', check('UNRESOLVED'))

                    provider.write_text(source + ' //! error\n')
                    importer.write_text('import Fixture;\nvoid use() { call(0); }\n')
                    extra = chapter / 'extra.cpp'
                    extra.write_text('import Fixture;\nvoid extra() { ' +
                                     ('call(0);' if name == 'clang' else '') + ' }\n')
                    primary.write_text(units + '// DRAFT-UNIT: extra.cpp\n' + deferred +
                                       '// DRAFT-DIAGNOSTICS: extra.cpp provider.cpp clang\n')
                    output = check('PASS')
                    self.assertIn('compile extra.cpp', output)
                    first = output.count('1 error location(s) expected, 1 error(s) reported')
                    self.assertEqual(first, 2 if name == 'clang' else 1)

    def test_preprocess_expectations_use_tokens_and_diagnostics(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            path = chapter / 'example.pp.cpp'
            ctx = kinds.Ctx(REPO, self.ctx.cut, {}, 'unavailable', self.ctx.work, self.ctx.timeout)

            def check(text, want):
                path.write_text(text)
                test, = discover.discover(root)
                code, output, _ = kinds.execute(test, ctx)
                self.assertEqual(code, want, output)

            check('#define PICK(x) x\nPICK(a)+ + b\n// PP-EXPECT: a + + b\n', 'PASS')
            check('#define PICK(x) x\nPICK(a)+ + b\n// PP-EXPECT: a ++ b\n', 'FAIL')
            check('#define HASH #\nHASH 3\n// PP-EXPECT: # 3\n', 'PASS')
            check('"//! error"\n// PP-EXPECT: "//! error"\n', 'PASS')
            check('#error expected //! error\n// PP-EXPECT:\n', 'PASS')
            check('#error unexpected\n// PP-EXPECT:\n', 'FAIL')

    def test_draft_preprocess_parts_check_each_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            chapter = root / 'draft'
            chapter.mkdir()
            primary = chapter / 'example.pp.cpp'
            first = chapter / 'example.part-1.cpp'
            second = chapter / 'example.part-2.cpp'
            primary.write_text(f'// DRAFT-PART: {first.name}\n// DRAFT-PART: {second.name}\n')
            first.write_text('#error expected //! error\n// PP-EXPECT:\n')
            second.write_text('#define TOKEN 42\nTOKEN\n// PP-EXPECT: 42\n')
            test, = discover.discover(root)
            self.assertEqual(state.affected([f'tests/draft/{second.name}'], [test])[0], [test])
            code, output, _ = kinds.execute(test, self.ctx)
            self.assertEqual(code, 'PASS', output)
            self.assertIn(first.name, output)
            self.assertIn(second.name, output)
            second.write_text('#define TOKEN 41\nTOKEN\n// PP-EXPECT: 42\n')
            code, output, _ = kinds.execute(test, self.ctx)
            self.assertEqual(code, 'FAIL', output)
            self.assertIn('-E output differs from PP-EXPECT', output)
            second.write_text('#define TOKEN 42\nTOKEN\n')
            code, output, _ = kinds.execute(test, self.ctx)
            self.assertEqual(code, 'UNRESOLVED', output)
            self.assertIn(f'{second.name}: a preprocessing part needs PP-EXPECT', output)


class Parts(unittest.TestCase):
    @unittest.skipUnless(all(shutil.which(t) for t in ('cmake', 'ctest', 'ninja')), 'needs CMake and Ninja')
    def test_build_requires_enabled_ctests(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            tools = root / 'tools'
            tools.mkdir()
            shutil.copy2(REPO / 'tools' / 'build', tools / 'build')
            sync = tools / 'sync-submodules'
            sync.write_text('#!/bin/sh\nexit 0\n')
            sync.chmod(0o700)
            (root / 'CMakeLists.txt').write_text('''\
cmake_minimum_required(VERSION 3.30)
project(build_gate LANGUAGES NONE)
option(YCXXC_BUILD_TESTS "Build the test" ON)
option(REGISTER_TEST "Register the test" ON)
add_custom_target(ycxxc ALL COMMAND "${CMAKE_COMMAND}" -E touch compiler-built)
if(YCXXC_BUILD_TESTS)
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ycxx-ctests-enabled" CONTENT "1\\n")
  add_custom_target(smoke ALL COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake" .)
  enable_testing()
  if(REGISTER_TEST)
    add_test(NAME smoke COMMAND "${CMAKE_COMMAND}" -P smoke.cmake)
    set_tests_properties(smoke PROPERTIES LABELS smoke)
  endif()
else()
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ycxx-ctests-enabled" CONTENT "0\\n")
endif()
''')
            (root / 'smoke.cmake').write_text('file(TOUCH test-ran)\n')

            def configure(build, *opts):
                subprocess.run(['cmake', '-S', root, '-B', build, '-G', 'Ninja', *opts],
                               check=True, capture_output=True, timeout=60)

            def run(build, *opts):
                return subprocess.run([tools / 'build', *opts], env={**os.environ, 'YCXX_BUILD_DIR': str(build)},
                                      stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60)

            def require_disabled(build):
                disabled = run(build)
                self.assertNotEqual(disabled.returncode, 0, disabled.stdout)
                self.assertIn('-DYCXXC_BUILD_TESTS=ON', disabled.stdout)
                self.assertFalse((build / 'test-ran').exists())

            warm = root / 'warm'
            enabled = run(warm)
            self.assertEqual(enabled.returncode, 0, enabled.stdout)
            (warm / 'test-ran').unlink()
            registration = warm / 'CTestTestfile.cmake'
            stale_registration = registration.read_bytes()
            override = root / 'disable-tests.cmake'
            override.write_text('set(YCXXC_BUILD_TESTS OFF)\n')
            configure(warm, f'-DCMAKE_PROJECT_INCLUDE={override}')
            self.assertIn('YCXXC_BUILD_TESTS:BOOL=ON', (warm / 'CMakeCache.txt').read_text().splitlines())
            # Reproduce the stale registration even if a newer CMake cleans up its old file.
            registration.write_bytes(stale_registration)
            require_disabled(warm)

            configure(warm, '-DCMAKE_PROJECT_INCLUDE=', '-DYCXXC_BUILD_TESTS=OFF')
            registration.write_bytes(stale_registration)
            self.assertTrue((warm / 'smoke.cmake').is_file())

            fresh = root / 'fresh'
            configure(fresh, '-DYCXXC_BUILD_TESTS=OFF')
            for build in (fresh, warm):
                with self.subTest(build=build.name):
                    require_disabled(build)

            empty = root / 'empty'
            configure(empty, '-DREGISTER_TEST=OFF')
            no_tests = run(empty)
            self.assertNotEqual(no_tests.returncode, 0, no_tests.stdout)
            self.assertIn('No tests were found', no_tests.stdout)

            opt_out = root / 'opt-out'
            compiler_only = run(opt_out, '--no-tests')
            self.assertEqual(compiler_only.returncode, 0, compiler_only.stdout)
            self.assertTrue((opt_out / 'compiler-built').is_file())
            self.assertFalse((opt_out / 'smoke.cmake').exists())
            no_smoke = run(opt_out, '--no-smoke')
            self.assertEqual(no_smoke.returncode, 0, no_smoke.stdout)
            self.assertTrue((opt_out / 'smoke.cmake').is_file())
            self.assertFalse((opt_out / 'test-ran').exists())
            for option in ('--no-tests', '--no-smoke'):
                with self.subTest(option=option):
                    skipped = run(warm, option)
                    self.assertEqual(skipped.returncode, 0, skipped.stdout)
                    self.assertFalse((warm / 'test-ran').exists())

    def test_draft_initializer_placeholder_fragments(self):
        extractor = runpy.run_path(str(REPO / 'tools' / 'draft-examples'))

        def fragment(source, reports):
            example = extractor['Example']('class.base.init', 'class', 1, 1, 'fixture.tex', 1)
            example.blocks.append(('codeblock', '', source.splitlines()))
            example.build()
            return extractor['is_fragment'](example, reports)

        placeholder = 'struct A {\n  int i = /* some integer expression */ ;\n};\n'
        clang = (1, [(2, 'expected expression')])
        gcc_message = 'expected primary-expression at end of input'
        gcc = (1, [(2, gcc_message)])
        self.assertIn('line 2: expected expression', fragment(placeholder, (clang, gcc)) or '')
        gcc_before = (1, [(2, 'expected primary-expression before ‘;’ token')])
        self.assertIsNotNone(fragment(placeholder, (clang, gcc_before)))
        self.assertIsNone(fragment(placeholder.replace('/* some integer expression */', ''), (clang, gcc)))
        self.assertIsNone(fragment(placeholder.replace('some integer expression', 'misplaced annotation'), (clang, gcc)))
        self.assertIsNone(fragment(placeholder.replace('int i', 'return i'), (clang, gcc)))
        self.assertIsNone(fragment('int i = ;\n', ((1, [(1, 'expected expression')]),
                                                  (1, [(1, "expected primary-expression before ';' token")]))))
        self.assertIsNone(fragment(placeholder.replace(';\n', '; // OK\n', 1), (clang, gcc)))
        self.assertIsNone(fragment(placeholder, (clang, (0, []))))
        self.assertIsNone(fragment(placeholder, (clang, (1, [(3, gcc_message)]))))
        self.assertIsNone(fragment(placeholder + 'int main(\n',
                                   (clang, (1, [*gcc[1], (4, "expected ')' at end of input")]))))

    def test_draft_error_at_numbered_line(self):
        extractor = runpy.run_path(str(REPO / 'tools' / 'draft-examples'))

        def example_with(*blocks):
            example = extractor['Example']('basic.scope.class', 'basic', 1, 1, 'fixture.tex', 1)
            example.blocks.extend(('codeblock', '', block.splitlines()) for block in blocks)
            example.build()
            return example

        example = example_with('std::size_t n; // #1\nint a; // error at #1',
                               '// error at #2a\nint b; // #2a\nint c; // error')
        self.assertEqual(example.skip, '')
        self.assertEqual(example.kind, 'reject')
        self.assertEqual(example.marked('error'), {2, 6, 7})
        self.assertEqual(discover.markers_in('// generated header\n' + example.body()),
                         [(3, None), (7, None), (8, None)])
        self.assertEqual(extractor['verdict'](example, 1, [(2, ''), (6, ''), (7, '')]), 'agree')

        self.assertIn('#1', example_with('int a; // error at #1').skip)
        self.assertIn('#1', example_with('int a; // #1\nint b; // #1\nint c; // error at #1').skip)

    def test_draft_generator_routes_deferred_errors(self):
        extractor = runpy.run_path(str(REPO / 'tools' / 'draft-examples'))
        example = extractor['Example']('basic.link', 'basic', 1, 1, 'fixture.tex', 1)
        example.blocks.extend([
            ('codeblocktu', '', ['export module Fixture;', 'export int value;']),
            ('codeblocktu', '', ['import Fixture;']),
        ])
        first, second = f'{example.id}.unit-1.cpp', f'{example.id}.unit-2.cpp'
        provider = {'blocks': [1], 'module': 'Fixture', 'errors': [2]}
        importer = {'blocks': [2], 'diagnostics_from': [1]}

        def generate(*units):
            return extractor['case_artifacts'](example, {'translation_units': units})

        kind, directives, _, files = generate(provider, importer)
        self.assertEqual(kind, 'reject')
        self.assertIn(f'// DRAFT-DIAGNOSTICS: {second} {first}', directives)
        self.assertIn('export int value; //! error', files[first])
        self.assertNotIn('//! error', files[second])
        with self.assertRaisesRegex(ValueError, 'earlier translation unit'):
            generate(provider, {**importer, 'diagnostics_from': [2]})
        with self.assertRaisesRegex(ValueError, 'already assigned'):
            generate(provider, {**importer, 'diagnostics_from': [1, 1]})
        fixture = 'fixture.cpp'
        units = [provider, {'blocks': [2]}, {'fixture': fixture, 'diagnostics_from': [1]}]
        _, directives, _, _ = extractor['case_artifacts'](example, {
            'translation_units': units, 'files': {fixture: 'import Fixture;\n'},
        })
        self.assertIn(f'// DRAFT-DIAGNOSTICS: {fixture} {first}', directives)
        _, directives, _, _ = extractor['case_artifacts'](example, {
            'translation_units': [provider, importer, {'fixture': fixture, 'oracle_diagnostics_from': {'gcc': [1]}}],
            'files': {fixture: 'import Fixture;\n'},
        })
        self.assertIn(f'// DRAFT-DIAGNOSTICS: {fixture} {first} gcc', directives)

    def test_markers(self):
        text = 'a //! error\n//! error@+1:5\nb\nc //! error@1 //! error@-1:2\n'
        self.assertEqual(discover.markers_in(text), [(1, None), (3, 5), (1, None), (3, 2)])
        text = 'a //! warning\n//! error@+1 //! warning@+2:3\n'
        self.assertEqual(discover.markers_in(text), [(3, None)])
        self.assertEqual(discover.markers_in(text, 'warning'), [(1, None), (4, 3)])

    def test_compiler_specific_markers(self):
        text = ('a //! error\n'
                'b //! error[gcc]@+1:4\n'
                'c //! error[clang]\n')
        self.assertEqual(discover.markers_in(text, compiler='gcc'), [(1, None), (3, 4)])
        self.assertEqual(discover.markers_in(text, compiler='clang'), [(1, None), (3, None)])
        self.assertEqual(discover.markers_in(text, compiler='ycxx'), [(1, None)])

    def test_incremental_format(self):
        states = incremental.parse('// h\n--- a.cpp\nx\n--- b.h\ny\n=== edit\n--- b.h\nz\n=== edit\n--- delete b.h\n')
        self.assertEqual(states, [{'a.cpp': 'x\n', 'b.h': 'y\n'}, {'a.cpp': 'x\n', 'b.h': 'z\n'}, {'a.cpp': 'x\n'}])
        for bad in ('--- delete a.h\n', '--- ../x\n', '--- a\n=== frob\n', '=== edit\n',
                    '--- a\nx\n=== edit\n--- delete b\n'):
            with self.assertRaises(ValueError, msg=bad):
                incremental.parse(bad)

    def test_incremental_daemon_runtime_root(self):
        with tempfile.TemporaryDirectory() as d:
            scope = Path(d) / 'scope'
            runtime = Path(d) / 'runtime'
            runtime.mkdir()
            for root, expected in (('/short temp', '/short temp'), ('/' + 'x' * 108, '/tmp')):
                with (self.subTest(root=root), mock.patch.dict(os.environ, TMPDIR=root),
                      mock.patch.object(incremental.tempfile, 'mkdtemp', return_value=str(runtime)) as mkdir):
                    daemon = incremental.Daemon('unused', scope)
                    mkdir.assert_called_once_with(prefix='yi', dir=expected)
                    self.assertEqual(daemon.env['YCXX_RUNTIME_DIR'], str(runtime))

    def test_normalize_pp(self):
        self.assertEqual(kinds.normalize_pp('# 1 "a.cpp"\n\nint   x =  1 ;\n#line 3\n#pragma once\n'),
                         ['int x = 1 ;', '#pragma once'])

    def test_shards_partition(self):
        tests = [discover.Test(f't{i}', Path(), 'own', 'run') for i in range(23)]
        secs = lambda tid: 1 + int(tid[1:]) % 5
        parts = [state.shard(tests, secs, i, 4) for i in range(1, 5)]
        ids = [t.id for p, _ in parts for t in p]
        self.assertEqual(sorted(ids), sorted(t.id for t in tests))  # every test once
        loads = [load for _, load in parts]
        self.assertLessEqual(max(loads) - min(loads), 5)  # balanced within the longest test
        self.assertEqual(parts, [state.shard(list(reversed(tests)), secs, i, 4) for i in range(1, 5)])

    def test_state_and_merge(self):
        with tempfile.TemporaryDirectory() as d:
            s = state.State(d, 'main', 'clang')
            s.update({'a': ('FAIL', 1.0), 'b': ('PASS', 2.0)}, 'c1')
            s = state.State(d, 'feature/x', 'clang')
            self.assertTrue(s.inherited)
            self.assertEqual(s.failing, {'a'})  # a new branch starts from main's failures
            self.assertEqual(s.secs('b'), 2.0)
            s.update({'a': ('PASS', 1.5), 'c': ('TIMEOUT', 9.0)}, 'c2')
            s = state.State(d, 'feature/x', 'clang')
            self.assertFalse(s.inherited)
            self.assertEqual(s.failing, {'c'})
            # Two shards restored from the same state; each ran its own tests.
            with tempfile.TemporaryDirectory() as s1, tempfile.TemporaryDirectory() as s2:
                state.State(s1, 'main', 'clang').update({'a': ('PASS', 1.0)}, 'c3')
                state.State(s2, 'main', 'clang').update({'d': ('FAIL', 3.0)}, 'c3')
                state.merge(d, [s1, s2])
            m = state.State(d, 'main', 'clang')
            self.assertEqual(m.failing, {'d'})
            self.assertEqual(m.secs('d'), 3.0)

    def test_crash_is_not_a_rejection(self):
        from .transcript import Run
        ctx = kinds.Ctx(REPO, None, {}, 'clang', Path(), 1)
        f = str(REPO / 'x.cpp')
        r = Run(-11, '', f'{f}:1:1: error: boom\n', 0.0)
        problems, _ = kinds.verdict_problems(ctx, r, {(f, 1, None)}, REPO)
        self.assertTrue(any('crashed' in p for p in problems))

    def test_xfail_list_never_covers_a_crash(self):
        # tests/features/ycxx.xfail turns a failure into XFAIL, but a crash stays a FAIL.
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'own').mkdir()
            (d / 'own' / 'a.accept.cpp').write_text('int x;\n')
            test = discover.discover(d)[0]
            for status, want in ((1, 'XFAIL'), (134, 'FAIL')):
                exe = d / f'cxx{status}'
                exe.write_text(f'#!/bin/sh\necho "$3:1:1: error: no" >&2\nexit {status}\n')
                exe.chmod(0o755)
                cut = toolchain.Compiler('ycxx', str(exe), {'syntax'}, {test.id: 'expected'})
                # The timeout only guards a hang: this checks a classification, not wall time, and a
                # loaded machine once took 5 s to start the shell script (#145).
                code, output, _ = kinds.execute(test, kinds.Ctx(REPO, cut, {}, 'clang', d / 'work', 120))
                self.assertEqual(code, want, output)

    def test_xfail_checks_the_first_compiler_error(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'own').mkdir()
            (d / 'own' / 'a.accept.cpp').write_text('int x;\n')
            test = discover.discover(d)[0]
            compiler = d / 'fake-ycxx'
            cut = toolchain.Compiler('ycxx', str(compiler), {'syntax'},
                                     {test.id: 'known gap\tfirst-error: known diagnostic'})
            ctx = kinds.Ctx(REPO, cut, {}, 'clang', d / 'work', 120)
            for status, first, want in ((1, 'known diagnostic', 'XFAIL'),
                                        (1, 'another diagnostic', 'FAIL'),
                                        (1, None, 'FAIL'), (0, None, 'XPASS'),
                                        (134, 'known diagnostic', 'FAIL')):
                with self.subTest(status=status, first=first):
                    script = '#!/bin/sh\n'
                    if first:
                        script += ('echo "$3:1:1: warning: before the error" >&2\n'
                                   f'echo "$3:1:1: error: {first}" >&2\n'
                                   'echo "$3:2:1: error: known diagnostic" >&2\n')
                    compiler.write_text(script + f'exit {status}\n')
                    compiler.chmod(0o755)
                    details = {}
                    code, output, _ = kinds.execute(test, ctx, report_details=details)
                    self.assertEqual(code, want, output)
                    if status == 1:
                        self.assertEqual(details.get('first_error'), first)
                    if status == 1 and want == 'FAIL':
                        self.assertIn("failed for another reason: expected first error 'known diagnostic'", output)

    def test_runtime_output_is_not_a_compiler_error(self):
        transcript = Transcript('/path/to/ycxx')
        transcript.run('run', ['sh', '-c', 'echo "x.cpp:1:1: error: a program message" >&2; exit 1'])
        self.assertIsNone(transcript.first_error)

    def test_features_limited_to_hosts(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'tests' / 'features').mkdir(parents=True)
            (d / 'tests' / 'features' / 'ycxx.txt').write_text('syntax\nrun darwin-arm64  # one target\n')
            self.assertEqual(toolchain.ycxx_features(d, 'darwin-arm64'), {'syntax', 'run'})
            self.assertEqual(toolchain.ycxx_features(d, 'linux-x86_64'), {'syntax'})
            self.assertRegex(toolchain.HOST, r'^\w+-\w+$')

    def test_cross_target(self):
        """tools/test --target (#1991): the target's host name picks the features and expected
        failures, ycxx and Clang get the target's flags, GCC is no oracle, and a program needs an
        emulator to run."""
        self.assertEqual(toolchain.target_host('aarch64-unknown-linux-gnu'), 'linux-arm64')
        self.assertEqual(toolchain.target_host('wasm32-unknown-unknown'), 'wasm32-unknown')
        self.assertEqual(toolchain.target_host('wasm32-wasip1'), 'wasm32-wasip1')
        self.assertEqual(toolchain.target_host('wasm32-wasi'), 'wasm32-wasip1')
        self.assertEqual(toolchain.target_host('wasm64-unknown-unknown'), 'wasm64-unknown')
        self.assertEqual(toolchain.target_host('wasm64-wasip1'), 'wasm64-wasip1')
        self.assertEqual(toolchain.target_host('wasm64-wasi'), 'wasm64-wasip1')
        self.assertEqual(toolchain.target_host(None), toolchain.HOST)
        with self.assertRaises(ValueError):
            toolchain.target_host('riscv64-linux-gnu')
        other = next(t for t, h in toolchain.TARGETS.items() if h != toolchain.HOST)
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(os.environ, {'YCXX_FEATURES': ''}):
            d = Path(d)
            (d / 'tests' / 'features').mkdir(parents=True)
            host = toolchain.target_host(other)
            (d / 'tests' / 'features' / 'ycxx.txt').write_text(f'syntax\nrun {host}  # #1\n')
            (d / 'tests' / 'features' / 'ycxx.xfail').write_text(f'own/a.accept.cpp@{host} there (#1)\n')
            c = toolchain.discover(d, other, '/sysroot')
            self.assertEqual(c['ycxx'].features, {'syntax', 'run'})
            self.assertEqual(c['ycxx'].xfail, {'own/a.accept.cpp': 'there (#1)'})
            self.assertEqual(c['ycxx'].target_flags, [f'--target={other}', '--sysroot=/sysroot'])
            self.assertEqual(c['clang'].target_flags, [f'--target={other}', '--sysroot=/sysroot'])
            self.assertIn('no GCC oracle', c['gcc'].lacks('syntax'))
            self.assertIn('emulator', c['ycxx'].lacks('run'))
            self.assertEqual(c['ycxx'].lacks('syntax') == '', c['ycxx'].available)
            self.assertNotIn('run', toolchain.discover(d, other, None, ('emu',))['ycxx'].why_lacking)
            self.assertEqual(c['ycxx'].syntax('a.cpp')[1:4], ['-std=c++26', f'--target={other}', '--sysroot=/sysroot'])
        t = discover.Test('own/a.accept.cpp', Path('a.accept.cpp'), 'own', 'accept', {'REQUIRES': ['darwin']})
        self.assertEqual(kinds.Ctx(REPO, None, {}, 'clang', Path(), 1, 'darwin-arm64').platform, 'darwin')
        ctx = kinds.Ctx(REPO, toolchain.Compiler('ycxx', None), {}, 'clang', Path(tempfile.gettempdir()) / 'ycxx-cross', 1, 'linux-arm64')
        self.assertEqual(kinds.execute(t, ctx)[0], 'UNSUPPORTED')
        # REQUIRES names a machine with a host name: x86-64 Linux's facts on linux-arm64 do not hold.
        t.directives['REQUIRES'] = ['linux-x86_64']
        self.assertIn('requires linux-x86_64', kinds.execute(t, ctx)[1])
        t.directives['REQUIRES'] = ['linux-arm64']  # then the compiler, which this one is not
        self.assertNotIn('requires', kinds.execute(t, ctx)[1])
        # WebAssembly / WASI emulator normalization, freestanding run gate, and REQUIRES: wasm / wasi.
        self.assertEqual(toolchain.normalize_emulator(('wasmtime',), 'wasm32-wasip1'),
                         ('wasmtime', '--dir=.', '--'))
        self.assertEqual(toolchain.normalize_emulator(('wasmtime',), 'wasm64-wasip1'),
                         ('wasmtime', '-W', 'memory64=y', '--dir=.', '--'))
        self.assertEqual(toolchain.normalize_emulator(('/usr/local/bin/wasmtime', '--dir=/tmp', '--'), 'wasm32-wasip1'),
                         ('/usr/local/bin/wasmtime', '--dir=/tmp', '--'))
        self.assertEqual(toolchain.normalize_emulator(('wasmtime', '-W', 'memory64=y', '--dir=.'), 'wasm64-wasip1'),
                         ('wasmtime', '-W', 'memory64=y', '--dir=.', '--'))
        self.assertEqual(toolchain.normalize_emulator(('qemu-aarch64', '-L', '/sys'), 'linux-arm64'),
                         ('qemu-aarch64', '-L', '/sys'))
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(os.environ, {'YCXX_FEATURES': ''}):
            d = Path(d)
            (d / 'tests' / 'features').mkdir(parents=True)
            (d / 'tests' / 'features' / 'ycxx.txt').write_text('syntax\nrun\n')
            self.assertNotIn('run', toolchain.discover(d, 'wasm32-wasip1', '/wasi', ('wasmtime',))['ycxx'].why_lacking)
            self.assertNotIn('run', toolchain.discover(d, 'wasm64-wasip1', None, ('wasmtime',))['ycxx'].why_lacking)
            self.assertIn('freestanding', toolchain.discover(d, 'wasm32-unknown-unknown', None, ('wasmtime',))['ycxx'].lacks('run'))
            self.assertIn('freestanding', toolchain.discover(d, 'wasm64-unknown-unknown', None, ('wasmtime',))['ycxx'].lacks('run'))
        for host, req, ok in (
            ('wasm32-wasip1', 'wasm', True), ('wasm32-wasip1', 'wasi', True),
            ('wasm64-wasip1', 'wasm', True), ('wasm64-wasip1', 'wasi', True),
            ('wasm32-unknown', 'wasm', True), ('wasm32-unknown', 'wasi', False),
            ('linux-x86_64', 'wasm', False), ('linux-x86_64', 'wasi', False),
        ):
            wt = discover.Test('own/w.accept.cpp', Path('w.accept.cpp'), 'own', 'accept', {'REQUIRES': [req]})
            if ok:
                kinds.check_requirements(wt, host, lambda _: '')
            else:
                with self.assertRaises(kinds.Unsupported):
                    kinds.check_requirements(wt, host, lambda _: '')

    def test_os_gates(self):
        """tools/check-os-gates (#659): every one-OS gate names its parity issue or design reason."""
        def check(files):
            with tempfile.TemporaryDirectory() as d:
                for name, text in files.items():
                    (Path(d) / name).parent.mkdir(parents=True, exist_ok=True)
                    (Path(d) / name).write_text(text)
                r = subprocess.run([sys.executable, '-I', str(REPO / 'tools' / 'check-os-gates'), '--root', d],
                                   capture_output=True, text=True)
                return r.returncode, r.stderr
        gated = '// REQUIRES: syntax linux\nint x;\n'
        self.assertEqual(check({'tests/own/a.accept.cpp': gated})[0], 1)
        self.assertEqual(check({'tests/own/a.accept.cpp': gated.replace('linux', 'darwin')})[0], 1)
        self.assertEqual(check({'tests/own/a.accept.cpp': gated + '// PARITY: later\n'})[0], 1)
        self.assertEqual(check({'tests/own/a.accept.cpp': gated + '// PARITY: #12 run it on Darwin\n'})[0], 0)
        self.assertEqual(check({'tests/own/a.accept.cpp': gated + '// PARITY: by design: glibc only\n'})[0], 0)
        self.assertEqual(check({'tests/own/a.accept.cpp': '// REQUIRES: syntax\n'})[0], 0)
        self.assertEqual(check({'tests/own/a.accept.cpp': gated.replace('linux', 'linux-x86_64')})[0], 1)
        self.assertEqual(check({'tests/features/ycxx.xfail': 'own/a.accept.cpp@linux-x86_64 why\n'})[0], 1)
        self.assertEqual(check({'tests/features/ycxx.xfail':
                                'own/a.accept.cpp@linux-x86_64 why\tfirst-error: found #42\n'})[0], 1)
        self.assertEqual(check({'tests/features/ycxx.xfail': 'own/a.accept.cpp@linux-x86_64 why (#3)\nown/b.accept.cpp no host\n'})[0], 0)
        self.assertEqual(check({'tests/features/ycxx.txt': 'syntax\nrun darwin-arm64\n'})[0], 1)
        self.assertEqual(check({'tests/features/ycxx.txt': '# hosted Linux is #9\nrun darwin-arm64\n'})[0], 0)
        cmake = 'if(APPLE)\n  add_test(NAME t COMMAND t)\nendif()\n'
        self.assertEqual(check({'tests/unit/x/CMakeLists.txt': cmake})[0], 1)
        self.assertEqual(check({'tests/unit/x/CMakeLists.txt': '# PARITY: #5\n' + cmake})[0], 0)
        self.assertEqual(check({'tests/unit/x/CMakeLists.txt': 'if(APPLE)\n  set(X 1)\nendif()\n'})[0], 0)
        for gate in ('if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")\n  add_test(NAME t COMMAND t)\nendif()\n',
                     'if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64"\n   AND APPLE)\n  add_test(NAME t COMMAND t)\nendif()\n',
                     'if(APPLE)\n  set(X 1)\nelse()\n  add_test(NAME t COMMAND t)\nendif()\n',
                     'if(WIN32)\n  add_subdirectory(sub)\nendif()\n'):
            self.assertEqual(check({'tests/unit/x/CMakeLists.txt': gate})[0], 1, gate)
        self.assertEqual(check({'tests/incremental/a.incr': '// ACTION: syntax\n--- a.cpp\n// REQUIRES: linux\n'})[0], 0)

    def test_xfail_reasons_keep_issue_numbers(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'tests' / 'features').mkdir(parents=True)
            (d / 'tests' / 'features' / 'ycxx.xfail').write_text(
                '# a comment\nown/a.accept.cpp needs x (#12)\nown/b.accept.cpp needs y #34  # trailing comment\n'
                'own/c.accept.cpp needs z (#56)\tfirst-error: unexpected # in a directive\n')
            self.assertEqual(toolchain.ycxx_xfails(d), {
                'own/a.accept.cpp': 'needs x (#12)', 'own/b.accept.cpp': 'needs y #34',
                'own/c.accept.cpp': 'needs z (#56)\tfirst-error: unexpected # in a directive',
            })

    def test_update_xfail_diagnostics_selects_requested_host_rows(self):
        refresh = runpy.run_path(str(REPO / 'tools' / 'update-xfail-diagnostics'))['refresh']
        first = 'own/a.accept.cpp'
        second = 'own/b.accept.cpp'
        text = (f'# keep this comment\n{first}@linux-arm64 missing support (#21)\n'
                f'{first}@darwin-arm64 another cause (#22)\tfirst-error: older error\n'
                f'{second} another case\n')
        meta = {'compiler under test': 'ycxx', 'target host': 'darwin-arm64'}
        report = {'meta': meta, 'tests': [
            {'name': first, 'code': 'FAIL', 'first_error': 'unexpected # in a directive'},
            {'name': second, 'code': 'XFAIL', 'first_error': 'not selected'},
        ]}
        self.assertEqual(refresh(text, report, {first}),
                         text.replace('older error', 'unexpected # in a directive'))
        with self.assertRaisesRegex(ValueError, 'no expected-failure row'):
            refresh(text, {'meta': {**meta, 'target host': 'linux-x86_64'}, 'tests': report['tests']}, {first})
        with self.assertRaisesRegex(ValueError, 'more than one result'):
            refresh(text, {'meta': meta, 'tests': [report['tests'][0]] * 2}, {first})
        with self.assertRaisesRegex(ValueError, 'recorded compiler error'):
            refresh(text, {'meta': meta, 'tests': [{'name': first, 'code': 'PASS'}]}, {first})

    def test_xfail_directive_hosts(self):
        t = discover.Test('own/a.accept.cpp', Path('a.accept.cpp'), 'own', 'accept',
                          {'XFAIL': ['gcc@darwin-arm64 only there', 'clang,ycxx@linux-x86_64 two']})
        self.assertEqual(kinds.xfail_reason(t, 'gcc', 'darwin-arm64'), 'only there')
        self.assertIsNone(kinds.xfail_reason(t, 'gcc', 'linux-x86_64'))
        self.assertEqual(kinds.xfail_reason(t, 'clang', 'darwin-arm64'), 'two')
        self.assertEqual(kinds.xfail_reason(t, 'ycxx', 'linux-x86_64'), 'two')
        self.assertIsNone(kinds.xfail_reason(t, 'ycxx', 'darwin-arm64'))

    def test_xfails_limited_to_hosts(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'tests' / 'features').mkdir(parents=True)
            (d / 'tests' / 'features' / 'ycxx.xfail').write_text(
                'own/common.accept.cpp common failure\n'
                'own/scoped.accept.cpp@linux-x86_64 Linux failure\n'
                'own/scoped.accept.cpp@darwin-arm64 Darwin failure\n'
                'own/linux.accept.cpp@linux-x86_64 Linux only\n'
            )
            self.assertEqual(toolchain.ycxx_xfails(d, 'darwin-arm64'), {
                'own/common.accept.cpp': 'common failure', 'own/scoped.accept.cpp': 'Darwin failure',
            })
            self.assertEqual(toolchain.ycxx_xfails(d, 'linux-x86_64'), {
                'own/common.accept.cpp': 'common failure', 'own/scoped.accept.cpp': 'Linux failure',
                'own/linux.accept.cpp': 'Linux only',
            })

    def test_unsupported_keeps_a_failure(self):
        with tempfile.TemporaryDirectory() as d:
            state.State(d, 'b', 'clang').update({'a': ('FAIL', 1.0)}, 'c1')
            state.State(d, 'b', 'clang').update({'a': ('UNSUPPORTED', 0.0)}, 'c2')
            self.assertEqual(state.State(d, 'b', 'clang').failing, {'a'})

    def test_shards_partition_the_whole_plan(self):
        # With a failing test in the failed stage, the shards of failed, core and wider together
        # list every test exactly once.
        with tempfile.TemporaryDirectory() as d:
            state.State(d, 'b', 'clang').update({'own/smoke/exit-status.run.cpp': ('FAIL', 1.0)}, 'c1')
            Path(d, 'last-run.json').unlink()
            def listed(*extra):
                p = subprocess.run([sys.executable, str(REPO / 'tools' / 'test'), '--list', '--cxx', 'clang',
                                    '--state', d, '--branch', 'b', 'failed', 'core', 'wider', *extra],
                                   capture_output=True, text=True, check=True)
                return [l.split('\t')[0] for l in p.stdout.splitlines() if l and not l.startswith('#')]
            whole = listed()
            parts = [t for i in (1, 2, 3) for t in listed('--shard', f'{i}/3')]
            self.assertEqual(sorted(parts), sorted(whole))
            self.assertEqual(len(parts), len(set(parts)))

    def test_no_unsupported(self):
        # An UNSUPPORTED test passes a run, but fails it with --no-unsupported, and so does a
        # selection that runs nothing: a CI step that must run its tests cannot go green vacuously.
        # No test runs a compiler here, so ycxx is a stub: the policy stage runs this before ycxx
        # is built (#159).
        inc = 'incremental/smoke/inline-function-body.incr'
        with tempfile.TemporaryDirectory() as d:
            features = Path(d) / 'features.txt'
            features.write_text('syntax\npreprocess\n')  # no "incremental": the test is UNSUPPORTED
            stub = Path(d) / 'ycxx'
            stub.write_text('#!/bin/sh\necho "ycxx stub: never runs a test" >&2\nexit 2\n')
            stub.chmod(0o755)
            env = dict(os.environ, YCXX_FEATURES=str(features), YCXX=str(stub))
            def status(stage, what, *flags):
                return subprocess.run([sys.executable, str(REPO / 'tools' / 'test'), '--cxx', 'ycxx', '--state', d,
                                       '--no-state', '-q', *flags, stage, what], capture_output=True, text=True,
                                      env=env).returncode
            self.assertEqual(status('wider', inc), 0)
            self.assertEqual(status('wider', inc, '--no-unsupported'), 1)
            self.assertEqual(status('core', inc), 0)  # the core stage selects no incremental/ test
            self.assertEqual(status('core', inc, '--no-unsupported'), 1)

    def test_affected(self):
        tests = [
            discover.Test('own/a.run.cpp', Path(), 'own', 'run'),
            discover.Test('own/b.run.cpp', Path(), 'own', 'run'),
            discover.Test('own/pp/macros.pp.cpp', Path(), 'own', 'preprocess'),
            discover.Test('own/smoke/ok.accept.cpp', Path(), 'own', 'accept'),
        ]
        self.assertEqual([t.id for t in state.affected(['tests/own/a.run.cpp.stdout', 'README.md'], tests)[0]],
                         ['own/a.run.cpp'])
        self.assertEqual(len(state.affected(['tests/driver/kinds.py'], tests)[0]), len(tests))
        self.assertEqual(sorted(t.id for t in state.affected(['src/pp/unit.cppm'], tests)[0]),
                         ['own/pp/macros.pp.cpp', 'own/smoke/ok.accept.cpp'])
        self.assertEqual(state.affected(['src/unknown.cpp'], tests)[0], [])
        self.assertEqual(state.affected(None, tests)[0], [])
        self.assertEqual(state.affected_ctest_labels(['src/pp/unit.cppm', 'tests/unit/lex/lex_test.cpp']),
                         ['area:lex', 'area:pp'])

    def test_parity_requires_aarch64_load_patterns(self):
        patterns = 'src/target/aarch64/aarch64.patterns'
        inputs = (patterns, 'src/target/aarch64/select.cppm', 'src/target/x86_64/x86_64.cppm',
                  'src/ir/l2.cppm', 'tools/parity/l2-gaps.tsv')
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            for name in inputs:
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes((REPO / name).read_bytes())
            command = [sys.executable, str(REPO / 'tools/check-parity'), d]
            baseline = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(baseline.returncode, 0, baseline.stderr)

            path = root / patterns
            # Leave the disabled declarations in comments and the selector's load references intact.
            load_rules = r'^([ \t]*pattern[ \t]+[^:\n]+:[ \t]*\([ \t]*load\b[^\n]*)'
            disabled, count = re.subn(load_rules, r'# \1', path.read_text(), flags=re.M)
            self.assertGreater(count, 0)
            path.write_text(disabled)
            result = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertIn('L2 `load`: the x86_64 back end handles it and aarch64 does not', result.stderr)

    def test_report_records_rebuilt_compiler_version(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            tests = root / 'tests'
            (tests / 'draft').mkdir(parents=True)
            (tests / 'draft' / 'identity.accept.cpp').write_text('int value;\n')
            (tests / 'features').mkdir()
            (tests / 'features' / 'ycxx.txt').write_text('syntax\n')

            compiler = root / 'build' / 'bin' / 'ycxx'
            compiler.parent.mkdir(parents=True)
            compiler.write_text('#!/bin/sh\n[ "$1" = --version ] || exit 1\n'
                                'echo "ycxx 0.0.1 (git 111111111, 2026-12-05)"\n')
            compiler.chmod(0o700)
            current = 'ycxx 0.0.1 (git 222222222, 2026-12-05)'
            replacement = root / 'replacement'
            replacement.write_text(f'#!/bin/sh\nif [ "$1" = --version ]; then\n  echo "{current}"\nfi\n')
            replacement.chmod(0o700)
            build = root / 'tools' / 'build'
            build.parent.mkdir()
            build.write_text('#!/bin/sh\nmv replacement build/bin/ycxx\n')
            build.chmod(0o700)

            env = {'PATH': os.defpath, 'YCXX_TOOLCHAINS': str(root / 'toolchains')}
            report_path = root / 'build' / 'test-logs' / 'report.json'
            with mock.patch.dict(os.environ, env, clear=True), mock.patch.multiple(driver, REPO=root, TESTS=tests):
                for stages in (('build', 'core'), ('core',)):
                    with self.subTest(stages=stages), redirect_stdout(StringIO()) as output:
                        status = driver.main(['--no-state', '--no-unsupported', '-j', '1', *stages, 'draft/identity'])
                        self.assertEqual(status, 0, output.getvalue())
                        report = json.loads(report_path.read_text())
                        self.assertEqual(report['counts'], {'PASS': 1})
                        self.assertEqual(report['meta']['ycxx'], f'{compiler}: {current}')

    def test_path_filter_skips_build_and_skip_xfail(self):
        with tempfile.TemporaryDirectory() as d:
            p = subprocess.run([sys.executable, str(REPO / 'tools' / 'test'), '--list', '--cxx', 'clang',
                                '--state', d, '--branch', 'b', 'own/smoke'],
                               capture_output=True, text=True, check=True)
            self.assertNotIn('# build:', p.stdout)
            self.assertIn('own/smoke/empty-main.accept.cpp', p.stdout)

            full = subprocess.run([sys.executable, str(REPO / 'tools' / 'test'), '--list', '--cxx', 'ycxx',
                                   '--state', d, '--branch', 'b', 'core', 'draft'],
                                  capture_output=True, text=True, check=True)
            skipped = subprocess.run([sys.executable, str(REPO / 'tools' / 'test'), '--list', '--cxx', 'ycxx',
                                      '--state', d, '--branch', 'b', '--skip-xfail', 'core', 'draft'],
                                     capture_output=True, text=True, check=True)
            full_ids = [l.split('\t')[0] for l in full.stdout.splitlines() if l and not l.startswith('#')]
            skip_ids = [l.split('\t')[0] for l in skipped.stdout.splitlines() if l and not l.startswith('#')]
            self.assertLess(len(skip_ids), len(full_ids))


class DiagnosticInventory(unittest.TestCase):
    def test_tracks_error_routes_with_source_coordinates(self):
        scan = runpy.run_path(str(REPO / 'tools/diagnostics/inventory'))
        sources = dict.fromkeys(scan['CATALOGS'], '')
        sources['src/pp/pp.cppm'] = (
            '  static std::string errors(const Value& v) { return v.error_details; }\n'
            '  std::format_to(std::back_inserter(result.region.error_details), "here: ");\n'
            '  result.region.error_details += text;\n'
            '  // static std::string errors(const Value& v);\n'
            '  auto example = R"(static std::string errors(const Value& v);)";\n'
        )
        sources['src/parse/parse.cppm'] = '    std::println(err, "error: {}", text);\n'
        sources['src/client/client.cppm'] = '    shared.notes.push_back(text);\n'
        sources['src/client/compile.cppm'] = '  std::format_to(std::back_inserter(d.err), "error: {}", text);\n'
        sources['src/project_build/project.cppm'] = (
            '  return {.exit_status = 1, .err = reason};\n'
            '  event.errors = publication.error();\n'
            '  if (event.errors == other.errors) return;\n'
        )
        found = [row[:4] for row in scan['inventory'](sources)]
        self.assertEqual(found, [
            ('src/client/client.cppm', 1, 5, 'queued-client-note'),
            ('src/client/compile.cppm', 1, 3, 'direct-error-buffer'),
            ('src/parse/parse.cppm', 1, 5, 'diagnostic-stream'),
            ('src/pp/pp.cppm', 1, 3, 'trace-error-callback'),
            ('src/pp/pp.cppm', 2, 3, 'direct-error-buffer'),
            ('src/pp/pp.cppm', 3, 3, 'direct-error-buffer'),
            ('src/project_build/project.cppm', 1, 29, 'direct-error-buffer'),
            ('src/project_build/project.cppm', 2, 3, 'trace-event-error'),
        ])

    def test_tracks_link_errors_returned_through_helpers(self):
        scan = runpy.run_path(str(REPO / 'tools/diagnostics/inventory'))
        sources = dict.fromkeys(scan['CATALOGS'], '')
        sources['src/link/elf.cppm'] = (
            'std::unexpected<std::string> object_error(Object o, std::string_view why);\n'
            'if (!symbol) return object_error(object, "undefined symbol");\n'
            '  return section_error(object, section, "bad relocation");\n'
        )
        sources['src/link/elf_hosted.cpp'] = (
            '  return fail("malformed ELF input");\n'
            '  else missing.push_back(std::format("undefined symbol {}", name));\n'
        )
        sources['src/link/link.cppm'] = (
            'void fail(std::string reason);\n'
            '  else fail(std::format("undefined symbol {}", name));\n'
            '  // fail("this is a comment");\n'
        )
        sources['src/project_build/manifest.cppm'] = '  fail("unknown rule");\n'
        found = [row[:3] for row in scan['inventory'](sources) if row[3] == 'link-error-helper']
        self.assertEqual(found, [
            ('src/link/elf.cppm', 2, 14),
            ('src/link/elf.cppm', 3, 3),
            ('src/link/elf_hosted.cpp', 1, 10),
            ('src/link/elf_hosted.cpp', 2, 8),
            ('src/link/link.cppm', 2, 8),
        ])

    def test_tracks_worker_startup_in_scoped_sources(self):
        scan = runpy.run_path(str(REPO / 'tools/diagnostics/inventory'))
        sources = dict.fromkeys(scan['CATALOGS'], '')
        sources['src/client/client.cppm'] = (
            '  exec::start_worker([] {});\n'
            '  std::jthread interactive([&] {});\n'
            '  // std::thread follower([] {});\n'
            '  auto example = "std::jthread misleading([] {})";\n'
        )
        sources['src/daemon/server.cppm'] = '  engine::Pool pool(options);\n'
        sources['src/daemon/watch_linux.cppm'] = '    auto worker = std::thread{[&] {}};\n'
        sources['src/parse/parser.cppm'] = '  std::thread outside([] {});\n'
        sources['src/project_build/project.cppm'] = '  auto pool = std::make_unique<engine::Pool>(options);\n'
        found = [row[:3] for row in scan['inventory'](sources) if row[3] == 'worker-startup']
        self.assertEqual(found, [
            ('src/client/client.cppm', 1, 3),
            ('src/client/client.cppm', 2, 3),
            ('src/daemon/server.cppm', 1, 3),
            ('src/daemon/watch_linux.cppm', 1, 19),
            ('src/project_build/project.cppm', 1, 15),
        ])


class DiagnosticAudit(unittest.TestCase):
    def setUp(self):
        self.audit_tool = runpy.run_path(str(REPO / 'tools/diagnostics/audit'))
        self.commit = 'a' * 40
        self.main = 'b' * 40
        self.evidence = {'commit': self.commit, 'regression': 'tests/daemon/trace.py',
                         'assertion': 'assert exact_range', 'surfaces': ['terminal']}

    def test_rejects_moving_baseline(self):
        with self.assertRaisesRegex(ValueError, 'full commit ID'):
            self.audit_tool['inventory_anchors']('origin/main')

    def test_committed_ledger_is_read_from_resolved_revision(self):
        main = self.audit_tool['main']
        args = ['audit', '--committed-ledger', '--main', 'origin/main']
        ledger_text = f'baseline = "{self.commit}"\nlabel = "line ← source"\n'
        audit = mock.Mock(return_value=(set(), [], 0, 0))
        with (mock.patch.dict(main.__globals__, {'audit': audit}), mock.patch.object(sys, 'argv', args),
              mock.patch('subprocess.check_output', side_effect=[self.main + '\n', ledger_text]) as git,
              redirect_stdout(StringIO())):
            self.assertEqual(main(), 0)
        self.assertEqual(git.call_args_list[0].args[0], ['git', 'rev-parse', '--verify', '--end-of-options',
                                                       'origin/main^{commit}'])
        self.assertEqual(git.call_args_list[1].args[0], ['git', 'cat-file', 'blob',
                                                       f'{self.main}:tools/diagnostics/coverage.toml'])
        self.assertEqual(git.call_args_list[1].kwargs['encoding'], 'utf-8')
        audit.assert_called_once_with({'baseline': self.commit, 'label': 'line ← source'}, self.main)

    def test_reporting_path_needs_an_applicable_surface(self):
        route = {'name': 'example', 'inapplicable': dict.fromkeys(self.audit_tool['SURFACES'], 'reason')}
        with self.assertRaisesRegex(ValueError, 'at least one applicable reporting surface'):
            self.audit_tool['covered_surfaces'](route, self.main, {}, {})

    def test_regression_assertion_must_exist_on_main(self):
        with mock.patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0, stdout='unrelated code')):
            route = {'name': 'example', 'verification': [self.evidence]}
            proof_source = {(self.commit, self.evidence['regression']): self.evidence['assertion']}
            with self.assertRaisesRegex(ValueError, f'assertion.*absent.*{self.main}'):
                self.audit_tool['covered_surfaces'](route, self.main, {}, proof_source)

    def test_verification_reads_a_regression_file(self):
        route = {'name': 'example', 'verification': [{**self.evidence, 'regression': 'tests/daemon'}]}
        tree = subprocess.CompletedProcess([], 1, stdout='')
        with mock.patch('subprocess.run', return_value=tree) as command:
            with self.assertRaisesRegex(ValueError, 'assertion.*absent'):
                self.audit_tool['covered_surfaces'](route, self.main, {self.commit: True}, {})
        self.assertEqual(command.call_args.args[0], ['git', 'cat-file', 'blob', f'{self.commit}:tests/daemon'])

    def test_mapping_a_branch_does_not_review_its_anchor(self):
        audit = self.audit_tool['audit']
        one_anchor = {'src/pp/unit.cppm:1:1 catalog-use'}
        route = {'name': 'example', 'anchors': sorted(one_anchor), 'verification': [self.evidence],
                 'inapplicable': dict.fromkeys(('lsp', 'json', 'interactive'), 'no channel')}
        ledger = {'baseline': self.commit, 'route': [route]}
        snapshot = subprocess.CompletedProcess([], 0, stdout=self.evidence['assertion'])
        with (mock.patch.dict(audit.__globals__, {'inventory_anchors': lambda _: one_anchor}),
              mock.patch('subprocess.run', return_value=snapshot)):
            self.assertEqual(audit(ledger, self.main), (one_anchor, [], 1, 1))
            ledger['reviewed'] = sorted(one_anchor)
            self.assertEqual(audit(ledger, self.main), (set(), [], 1, 1))

    def test_supplemental_anchor_counts_and_needs_a_pinned_route(self):
        audit = self.audit_tool['audit']
        revision = 'c' * 40
        baseline_anchor = 'src/pp/unit.cppm:1:1 catalog-use'
        new_anchor = 'src/parse/openmp.cpp:3:5 catalog-use'
        pinned = f'{revision}:{new_anchor}'
        snapshots = {self.commit: {baseline_anchor}, revision: {new_anchor}}
        ledger = {'baseline': self.commit, 'supplemental': [{'revision': revision, 'anchors': [new_anchor]}]}
        source = subprocess.CompletedProcess([], 0, stdout=self.evidence['assertion'])
        with (mock.patch.dict(audit.__globals__, {'inventory_anchors': snapshots.__getitem__}),
              mock.patch('subprocess.check_output', side_effect=lambda command, **_: 'commit\n' if command[1] == 'cat-file' else 'd' * 40),
              mock.patch('subprocess.run', return_value=source) as git):
            self.assertEqual(audit(ledger, self.main), ({baseline_anchor, pinned}, [], 2, 0))
            self.assertEqual([call.args[0][-2:] for call in git.call_args_list],
                             [[self.commit, revision], [revision, self.main]])
            ledger['route'] = [{'name': 'example', 'anchors': [new_anchor], 'verification': [self.evidence],
                                'inapplicable': dict.fromkeys(('lsp', 'json', 'interactive'), 'no channel')}]
            with self.assertRaisesRegex(ValueError, 'unknown inventory anchor'):
                audit(ledger, self.main)
            ledger['route'][0]['anchors'] = [pinned]
            ledger['reviewed'] = [pinned]
            self.assertEqual(audit(ledger, self.main), ({baseline_anchor}, [], 2, 1))

    def test_supplemental_anchors_require_known_coordinates_and_history(self):
        candidates = self.audit_tool['candidate_anchors']
        revision = 'c' * 40
        anchor = 'src/parse/openmp.cpp:3:5 catalog-use'
        entry = {'revision': revision, 'anchors': [anchor]}
        ledger = {'baseline': self.commit, 'supplemental': [entry]}
        with (mock.patch.dict(candidates.__globals__, {'inventory_anchors': lambda rev: set() if rev == self.commit else {anchor}}),
              mock.patch('subprocess.check_output') as object_lookup,
              mock.patch('subprocess.run', return_value=subprocess.CompletedProcess([], 0)) as git):
            entry['revision'] = 'origin/main'
            with self.assertRaisesRegex(ValueError, 'full commit ID'):
                candidates(ledger, self.main)
            entry['revision'] = self.commit
            with self.assertRaisesRegex(ValueError, 'after the baseline'):
                candidates(ledger, self.main)
            entry['revision'] = revision
            object_lookup.return_value = 'tag\n'
            with self.assertRaisesRegex(ValueError, 'must name a commit object'):
                candidates(ledger, self.main)
            git.assert_not_called()
            object_lookup.side_effect = lambda command, **_: 'commit\n' if command[1] == 'cat-file' else 'd' * 40
            git.side_effect = [subprocess.CompletedProcess([], 0), subprocess.CompletedProcess([], 1)]
            with self.assertRaisesRegex(ValueError, 'outside the audited history'):
                candidates(ledger, self.main)
            git.side_effect = None
            entry['anchors'] = ['src/parse/openmp.cpp:4:8 catalog-use']
            with self.assertRaisesRegex(ValueError, 'unknown inventory anchor'):
                candidates(ledger, self.main)
            entry['anchors'] = [anchor]
            ledger['supplemental'].append(entry.copy())
            with self.assertRaisesRegex(ValueError, 'duplicate supplemental anchor'):
                candidates(ledger, self.main)

            ledger['supplemental'][1]['revision'] = 'e' * 40
            with self.assertRaisesRegex(ValueError, 'duplicate supplemental anchor'):
                candidates(ledger, self.main)

            ledger['supplemental'].pop()
            with (mock.patch.dict(candidates.__globals__, {'inventory_anchors': lambda _: {anchor}}),
                  self.assertRaisesRegex(ValueError, 'duplicate supplemental anchor')):
                candidates(ledger, self.main)


if __name__ == '__main__':
    unittest.main()
