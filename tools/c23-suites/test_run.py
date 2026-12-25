"""Test the report boundary of the standalone C23 suite runner."""

from contextlib import redirect_stderr, redirect_stdout
from dataclasses import replace
import hashlib
from io import StringIO
import json
import os
from pathlib import Path
import runpy
import shutil
import signal
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

from test_fetch import FETCH, archive, pin


RUN = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'test-c23-suites'))


class RunnerLifecycle(unittest.TestCase):
    def test_sigterm_during_report_write_uses_restored_handler(self):
        worker = """
from contextlib import redirect_stdout
import os
import runpy
import signal
import sys

def synthetic_main(*, publish=print):
    publish('{}')
    return 0

class InterruptedOutput:
    def write(self, text):
        if text == '{}':
            os.kill(os.getpid(), signal.SIGTERM)
        return len(text)

guarded = runpy.run_path(sys.argv[1])['guarded_main']
guarded.__globals__['main'] = synthetic_main
signal.signal(signal.SIGTERM, signal.SIG_DFL)
with redirect_stdout(InterruptedOutput()):
    raise SystemExit(guarded())
"""
        runner = RUN['REPO'] / 'tools/test-c23-suites'
        result = subprocess.run([sys.executable, '-B', '-c', worker, str(runner)],
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, -signal.SIGTERM, result.stderr)

    def test_sigterm_cancels_command_and_discards_report(self):
        # Isolate both signal handlers and Transcript's permanent stop flag.
        worker = """
import os
from pathlib import Path
import runpy
import signal
import sys
import tempfile

guarded = runpy.run_path(sys.argv[1])['guarded_main']

def synthetic_main(*, publish=print):
    from tests.driver.transcript import Transcript

    with tempfile.TemporaryDirectory(dir='.', prefix='work-') as work:
        command = [sys.executable, '-B', '../block.py', str(os.getpid())]
        result = Transcript().run('run', command, cwd=work, timeout=20, combined_limit=65536)
    Path('cleaned').write_text(str(result.status))
    publish('{"unexpected": true}')
    return 0

guarded.__globals__['main'] = synthetic_main
signals = (signal.SIGINT, signal.SIGHUP, signal.SIGTERM)
before = list(map(signal.getsignal, signals))
status = guarded()
if list(map(signal.getsignal, signals)) != before:
    raise RuntimeError('signal handlers were not restored')
raise SystemExit(status)
"""
        # Have the command interrupt its runner only once it is running.
        blocker = """
import os
from pathlib import Path
import signal
import sys
import time

Path('../ready').write_text(str(os.getpid()))
os.kill(int(sys.argv[1]), signal.SIGTERM)
time.sleep(20)
"""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'block.py').write_text(blocker)
            runner = RUN['REPO'] / 'tools/test-c23-suites'
            result = subprocess.run([sys.executable, '-B', '-c', worker, str(runner)],
                                    cwd=root, capture_output=True, timeout=10)
            self.assertEqual(result.returncode, 128 + signal.SIGTERM, result.stderr)
            self.assertEqual(result.stdout, b'')
            self.assertEqual((root / 'cleaned').read_text(), str(-signal.SIGKILL))
            self.assertEqual(list(root.glob('work-*')), [])
            with self.assertRaises(ProcessLookupError):
                os.kill(int((root / 'ready').read_text()), 0)


class ReportSuites(unittest.TestCase):
    def setUp(self):
        paths = mock.patch.object(sys, 'path', [str(RUN['REPO']), *sys.path])
        paths.start()
        self.addCleanup(paths.stop)
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.cache = Path(temporary.name) / 'cache'
        self.cache.mkdir()
        self.case = 'tests/case.c'
        contents = b'int main(void) { return 0; }\n'
        self.files = {self.case: hashlib.sha256(contents).hexdigest()}
        data = archive([(f'release/{self.case}', contents)])
        self.pin = pin(data, self.files)
        archive_path = Path(temporary.name) / 'case.tar.gz'
        archive_path.write_bytes(data)
        self.clang_revision = '5b10d2d74929eae78912771222c9855af97496f4'
        self.clang_banner = f'clang version 23.1.6 (+{self.clang_revision[:12]})'
        self.suite_pins = {'c-testsuite': self.pin, 'gcc': {**self.pin, 'version': '16.2.0'},
                           'clang': {**self.pin, 'version': '23.1.6', 'revision': self.clang_revision}}
        self.roots = {name: FETCH['fetch'](name, suite_pin, self.cache, archive_path)[0]
                      for name, suite_pin in self.suite_pins.items()}
        self.pins = Path(temporary.name) / 'pins.json'
        self.pins.write_text(json.dumps(self.suite_pins), encoding='utf-8')
        self.read_cache = mock.Mock(wraps=FETCH['read_cache'])
        patched = mock.patch('runpy.run_path', return_value={**FETCH, 'PINS': self.pins, 'read_cache': self.read_cache})
        patched.start()
        self.addCleanup(patched.stop)

    def test_all_caches_authenticate_before_any_adapter_runs(self):
        (self.roots['clang'] / self.case).write_bytes(b'changed test bytes\n')
        observer = mock.Mock()
        stdout, stderr = StringIO(), StringIO()
        with mock.patch.dict(RUN['main'].__globals__, {'observe': observer}), redirect_stdout(stdout), redirect_stderr(stderr):
            with self.assertRaises(SystemExit) as finished:
                RUN['main'](['all', '--cache', str(self.cache)])
        self.assertEqual(finished.exception.code, 1)
        self.assertIn('cached file SHA-256 differs from the pin', stderr.getvalue())
        self.assertEqual(stdout.getvalue(), '')
        observer.assert_not_called()

    def test_single_suite_does_not_read_other_inventories(self):
        (self.roots['clang'] / 'inventory.json').unlink()
        observer = mock.Mock(return_value={'suite': 'gcc'})
        stdout = StringIO()
        with mock.patch.dict(RUN['main'].__globals__, {'observe': observer}), redirect_stdout(stdout):
            self.assertEqual(RUN['main'](['gcc', '--cache', str(self.cache)]), 0)
        self.assertEqual(observer.call_args.args[1], {'gcc': (self.roots['gcc'], self.suite_pins['gcc'], self.files)})
        self.assertEqual(json.loads(stdout.getvalue()), {'suite': 'gcc'})

    def test_all_routes_preserve_deferrals_and_peer_mismatches_in_json(self):
        from tests.driver import c_testsuite, clang_c23_oracles, gcc_c23_oracles, gcc_torture_reference, toolchain

        compilers = {name: toolchain.Compiler(name, f'/toolchain/{name}', version=f'{name} test', standard='c23')
                     for name in ('ycxx', 'gcc', 'clang')}
        compilers['gcc'].version = 'gcc version 16.2.0'
        compilers['clang'].version = self.clang_banner
        # Discovery runs in the caller's directory. Adapters run in private directories.
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(self.cache.parent)
        driver = Path.cwd() / 'build/bin/ycxx'
        driver.parent.mkdir(parents=True)
        driver.with_name('driver').touch(mode=0o755)
        driver.symlink_to('driver')
        compilers['ycxx'].exe = str(driver)
        discovered = {**compilers, 'ycxx': replace(compilers['ycxx'], exe='./build/bin/ycxx')}
        case_results = {
            'c-testsuite': {'totals': {'ycxx': {'unsupported': 1}}},
            'gcc': {'matched_upstream_preprocess': {'gcc': 1, 'clang': 0}},
            'clang': {'deferrals': {'lit conditions': 1}, 'reference_totals': {'mismatch': 1, 'deferred': 1}},
            'gcc-torture': {'reference_totals': {'gcc': {'pass': 6}, 'clang': {'pass': 6}}},
        }
        stdout = StringIO()
        native_target = 'test-native-target'
        with (mock.patch.object(toolchain, 'discover', return_value=discovered) as discover,
              mock.patch.object(toolchain, '_version', return_value='FileCheck test') as version,
              mock.patch.object(toolchain, 'TARGETS', {native_target: toolchain.HOST}),
              mock.patch.dict(RUN['main'].__globals__, {'default_target': mock.Mock(return_value=native_target)}),
              mock.patch.object(c_testsuite, 'run', return_value=case_results['c-testsuite']) as native,
              mock.patch.object(gcc_c23_oracles, 'run', return_value=case_results['gcc']) as gcc,
              mock.patch.object(clang_c23_oracles, 'run', return_value=case_results['clang']) as clang,
              mock.patch.object(gcc_torture_reference, 'run', return_value=case_results['gcc-torture']) as torture,
              redirect_stdout(stdout)):
            status = RUN['main'](['all', '--cache', str(self.cache), '--compat', 'gcc', '-j', '2',
                                  '--timeout', '7', '--filecheck', sys.executable])
        self.assertEqual(status, 0)
        discover.assert_called_once_with(RUN['REPO'], standard='c23')
        version.assert_called_once_with(sys.executable)
        native.assert_called_once_with(self.roots['c-testsuite'], self.pin['revision'], self.files, compilers,
                                       jobs=2, timeout=7, compatibility='gcc')
        gcc.assert_called_once_with(self.roots['gcc'], self.pin['revision'], self.files, compilers,
                                    jobs=2, timeout=7, compatibility='gcc')
        clang.assert_called_once_with(self.roots['clang'], self.clang_revision, self.files,
                                      clang=compilers['clang'].exe, filecheck=sys.executable, timeout=7,
                                      ycxx=compilers['ycxx'], compatibility='gcc')
        torture.assert_called_once_with(self.roots['gcc'], self.suite_pins['gcc'], self.files,
                                        compilers={name: compilers[name].exe for name in ('gcc', 'clang')}, timeout=7)
        self.assertCountEqual([call.args[0] for call in self.read_cache.call_args_list], self.roots.values())
        report = json.loads(stdout.getvalue())
        self.assertEqual(report['tools']['ycxx']['path'], str(driver))
        self.assertEqual(report['tools']['clang']['version'], self.clang_banner)
        self.assertEqual(report['tools']['FileCheck']['version'], 'FileCheck test')
        self.assertEqual(report['host'], toolchain.HOST)
        peers = report['peer_toolchains']
        self.assertEqual({name: peer['status'] for name, peer in peers.items()},
                         {'gcc': 'eligible', 'clang': 'eligible'})
        self.assertEqual(report['suites']['gcc-torture']['result']['peer_toolchains'], peers)
        for name, suite in report['suites'].items():
            cache_name = 'gcc' if name == 'gcc-torture' else name
            self.assertEqual(suite, {'cache': str(self.roots[cache_name]),
                                     'upstream_revision': self.suite_pins[cache_name]['revision'],
                                     'upstream_version': self.suite_pins[cache_name].get('version'),
                                     'archive_sha256': self.pin['sha256'],
                                     'inventory_sha256': self.pin['inventory_sha256'],
                                     'verified_file_count': 1, 'result': case_results[name]})

    def test_all_keeps_rows_when_filecheck_is_not_installed(self):
        from tests.driver import c_testsuite, clang_c23_oracles, gcc_c23_oracles, gcc_torture_reference, toolchain

        # Run the actual Clang adapter against an authenticated, synthetic FileCheck recipe.
        case = str(clang_c23_oracles.DIRECTORY / 'tokens.c')
        recipe = '%clang_cc1 -std=c23 -E %s | FileCheck %s'
        contents = f'// RUN: {recipe}\n// CHECK: int value;\nint value;\n'.encode()
        data = archive([(f'release/{case}', contents)])
        clang_pin = {**pin(data, {case: hashlib.sha256(contents).hexdigest()}), 'files': [case],
                     'version': '23.1.6', 'revision': self.clang_revision}
        bundle = self.cache.parent / 'tokens.tar.gz'
        bundle.write_bytes(data)
        FETCH['fetch']('clang', clang_pin, self.cache, bundle)
        self.pins.write_text(json.dumps({**self.suite_pins, 'clang': clang_pin}), encoding='utf-8')

        versions = {'ycxx': 'native', 'gcc': 'gcc 16.2.0', 'clang': self.clang_banner}
        compilers = {name: toolchain.Compiler(name, f'/synthetic/{name}', features={'preprocess'},
                                             version=version, standard='c23')
                     for name, version in versions.items()}
        stdout = StringIO()
        with (mock.patch.object(toolchain, 'discover', return_value=compilers),
              mock.patch.object(toolchain, 'TARGETS', {'native': toolchain.HOST}),
              mock.patch.dict(RUN['main'].__globals__, {'default_target': mock.Mock(return_value='native')}),
              mock.patch.dict(os.environ, {'PATH': str(self.cache.parent)}),
              mock.patch.object(clang_c23_oracles.Transcript, 'run', side_effect=AssertionError('unexpected command')),
              mock.patch.object(c_testsuite, 'run', return_value={'cases': [{'path': 'example.c'}]}),
              mock.patch.object(gcc_c23_oracles, 'run', return_value={'cases': [{'path': 'syntax.c'}]}),
              mock.patch.object(gcc_torture_reference, 'run', return_value={'direct_cases': [{'path': 'probe.c'}]}),
              redirect_stdout(stdout)):
            self.assertEqual(RUN['main'](['all', '--cache', str(self.cache)]), 0)
        report = json.loads(stdout.getvalue())
        self.assertIsNone(report['tools']['FileCheck']['path'])
        suites = report['suites']
        self.assertEqual(suites['c-testsuite']['result']['cases'], [{'path': 'example.c'}])
        self.assertEqual(suites['gcc']['result']['cases'], [{'path': 'syntax.c'}])
        self.assertEqual(suites['gcc-torture']['result']['direct_cases'], [{'path': 'probe.c'}])
        result = suites['clang']['result']
        self.assertEqual(result['run_count'], 1)
        row, = result['runs']
        self.assertEqual((row['path'], row['line'], row['upstream_run']), (case, 1, recipe))
        for compiler in ('reference', 'ycxx'):
            self.assertEqual(row[compiler]['verdict'], 'tool-unavailable')
            self.assertEqual(row[compiler]['reason'], 'FileCheck unavailable')
        self.assertEqual(result['evidence_totals']['ycxx'], {'tool-unavailable': 1})

    def test_all_rejects_invalid_explicit_filecheck_before_dispatch(self):
        from tests.driver import c_testsuite, clang_c23_oracles, gcc_c23_oracles, gcc_torture_reference, toolchain

        compilers = {name: toolchain.Compiler(name, None, standard='c23') for name in ('ycxx', 'gcc', 'clang')}
        blocked = self.cache.parent / 'not-executable'
        blocked.touch(mode=0o600)
        for path in ('', self.cache.parent / 'missing', blocked):
            stdout, stderr = StringIO(), StringIO()
            with (self.subTest(path=path),
                  mock.patch.object(toolchain, 'discover', return_value=compilers),
                  mock.patch('shutil.which', wraps=shutil.which) as lookup,
                  mock.patch.object(toolchain, '_version', side_effect=AssertionError('unexpected tool probe')),
                  mock.patch.object(c_testsuite, 'run') as native, mock.patch.object(gcc_c23_oracles, 'run') as gcc,
                  mock.patch.object(clang_c23_oracles, 'run') as clang,
                  mock.patch.object(gcc_torture_reference, 'run') as torture,
                  redirect_stdout(stdout), redirect_stderr(stderr)):
                with self.assertRaises(SystemExit) as finished:
                    RUN['main'](['all', '--cache', str(self.cache), '--filecheck', str(path)])
                self.assertEqual(finished.exception.code, 1)
                self.assertIn(f'FileCheck is not executable: {path}', stderr.getvalue())
                self.assertEqual(stdout.getvalue(), '')
                lookup.assert_called_once_with(str(path))
                for adapter in (native, gcc, clang, torture):
                    adapter.assert_not_called()

    def test_each_standalone_adapter_excludes_ineligible_peers(self):
        from tests.driver import c_testsuite, clang_c23_oracles, gcc_c23_oracles, toolchain

        adapters = {'c-testsuite': c_testsuite, 'gcc': gcc_c23_oracles, 'clang': clang_c23_oracles}
        controls = (
            ('gcc 15.2.0', 'clang version 22.1.0', 'version-mismatch', 'version-mismatch'),
            ('gcc 16.2.0', 'clang version 23.1.6 (+aaaaaaaaaaaa)', 'eligible', 'revision-mismatch'),
            ('gcc 16.2.0', self.clang_banner, 'target-mismatch', 'target-mismatch'),
        )
        for suite, adapter in adapters.items():
            for gcc, clang, gcc_status, clang_status in controls:
                versions = {'ycxx': 'native', 'gcc': gcc, 'clang': clang}
                compilers = {name: toolchain.Compiler(name, f'/synthetic/{name}', version=version, standard='c23')
                             for name, version in versions.items()}
                statuses = {'gcc': gcc_status, 'clang': clang_status}
                probe = mock.Mock(return_value='native' if gcc_status == 'eligible' else 'foreign')
                stdout = StringIO()
                with (self.subTest(suite=suite, statuses=statuses),
                      mock.patch.object(toolchain, 'discover', return_value=compilers),
                      mock.patch.object(toolchain, 'TARGETS', {'native': toolchain.HOST}),
                      mock.patch.dict(RUN['main'].__globals__, {'default_target': probe}),
                      mock.patch('shutil.which', return_value=None),
                      mock.patch.object(adapter, 'run', return_value={}) as run,
                      redirect_stdout(stdout)):
                    self.assertEqual(RUN['main']([suite, '--cache', str(self.cache)]), 0)
                    run.assert_called_once()
                    peers = json.loads(stdout.getvalue())['peer_toolchains']
                    self.assertEqual({name: peer['status'] for name, peer in peers.items()}, statuses)
                    if suite == 'clang':
                        self.assertIsNone(run.call_args.kwargs['clang'])
                        self.assertEqual(run.call_args.kwargs['ycxx'].exe, '/synthetic/ycxx')
                    else:
                        selected = run.call_args.args[3]
                        self.assertEqual(selected['ycxx'].exe, '/synthetic/ycxx')
                        for name, status in statuses.items():
                            if status == 'eligible':
                                self.assertEqual(selected[name].exe, f'/synthetic/{name}')
                            else:
                                self.assertIsNone(selected[name].exe)
                                self.assertEqual(selected[name].why_missing, status)

    def test_gcc_torture_uses_only_gcc_cache_and_defers_version_mismatch(self):
        from tests.driver import gcc_torture_reference, toolchain

        (self.roots['clang'] / 'inventory.json').unlink()
        compilers = {
            'gcc': toolchain.Compiler('gcc', '/synthetic/gcc', version='gcc (GCC) 15.2.0', standard='c23'),
            'clang': toolchain.Compiler('clang', './synthetic/clang', version=self.clang_banner, standard='c23'),
        }
        clang = str(Path(compilers['clang'].exe).absolute())
        triple = 'x86_64-linux-gnu'
        target_argv = [clang, '-dumpmachine']
        target_reply = subprocess.CompletedProcess(target_argv, 0, triple + '\n', '')
        invocation = ['gcc-torture', '--cache', str(self.cache), '--timeout', '7']
        stdout = StringIO()
        with (mock.patch.object(toolchain, 'HOST', 'linux-x86_64'),
              mock.patch.object(toolchain, 'discover', return_value=compilers) as discover,
              mock.patch('subprocess.run', return_value=target_reply) as target_probe,
              mock.patch.object(gcc_torture_reference, 'run',
                                return_value={'reference_totals': {'clang': {'pass': 1}}}) as torture,
              redirect_stdout(stdout)):
            self.assertEqual(RUN['main'](invocation), 0)
        self.read_cache.assert_called_once_with(self.roots['gcc'], self.suite_pins['gcc'])
        discover.assert_called_once_with(RUN['REPO'], standard='c23')
        target_probe.assert_called_once_with(target_argv, capture_output=True, text=True, timeout=7)
        torture.assert_called_once_with(self.roots['gcc'], self.suite_pins['gcc'], self.files,
                                        compilers={'gcc': None, 'clang': clang}, timeout=7)

        report = json.loads(stdout.getvalue())
        suites = report['suites']
        self.assertEqual(set(suites), {'gcc-torture'})
        self.assertEqual(suites['gcc-torture']['cache'], str(self.roots['gcc']))
        result = suites['gcc-torture']['result']
        self.assertEqual(result['reference_totals'], {'clang': {'pass': 1}})
        peers = result['peer_toolchains']
        self.assertEqual(peers, report['peer_toolchains'])
        self.assertEqual(peers['gcc']['status'], 'version-mismatch')
        self.assertEqual(peers['gcc']['required_version'], '16.2.0')
        self.assertEqual(peers['gcc']['version'], compilers['gcc'].version)
        self.assertEqual(peers['clang']['status'], 'eligible')
        self.assertEqual(peers['clang']['target'], triple)
        self.assertEqual(peers['clang']['required_revision'], self.clang_revision)
        self.assertEqual(peers['clang']['revision'], self.clang_revision[:12])
        self.assertEqual(peers['clang']['path'], clang)

        (self.roots['gcc'] / self.case).write_bytes(b'tampered synthetic cache bytes\n')
        stderr = StringIO()
        with (mock.patch.object(toolchain, 'discover') as discover,
              mock.patch.object(gcc_torture_reference, 'run') as torture,
              redirect_stderr(stderr), self.assertRaises(SystemExit) as finished):
            RUN['main'](invocation)
        self.assertEqual(finished.exception.code, 1)
        self.assertIn('cached file SHA-256 differs from the pin', stderr.getvalue())
        discover.assert_not_called()
        torture.assert_not_called()

    def test_checked_peer_requires_the_observed_clang_revision(self):
        from tests.driver import toolchain

        for banner, status in [('clang version 23.1.6 (+aaaaaaaaaaaa)', 'revision-mismatch'),
                               ('clang version 23.1.6', 'revision-unverified')]:
            compiler = toolchain.Compiler('clang', '/synthetic/clang', version=banner, standard='c23')
            with self.subTest(banner=banner), mock.patch('subprocess.run') as probe:
                peer = RUN['checked_peer'](compiler, self.suite_pins['clang'], toolchain, 7)
                self.assertEqual(peer['required_revision'], self.clang_revision)
                self.assertEqual(peer['status'], status)
                probe.assert_not_called()


if __name__ == '__main__':
    unittest.main()
