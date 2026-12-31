"""Independent verdict controls for the C23 freestanding cross-target sweep."""

from hashlib import sha256
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

from tests.daemon import c23_freestanding as sweep


X86 = 'x86_64-pc-linux-gnu'
ARM = 'aarch64-unknown-linux-gnu'
DARWIN = 'arm64-apple-darwin'
ERROR = b'case.c:3:8: error: incompatible types\n'


class FreestandingResult(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.world = SimpleNamespace(scope=Path(tmp.name).resolve(), cxx=Mock())
        self.obj = self.world.scope / 'result.o'
        self.expected = {(str(self.world.scope / 'case.c'), 3, 8)}

    def test_fixture_profile_validation(self):
        name = 'own/c23/selector.accept.c'
        path = self.world.scope / name
        path.parent.mkdir(parents=True)
        for flags in ('-fcompat=', '-fcompat=other', '-fcompat=spec -fcompat=spec',
                      '-fcompat=gcc\n// FLAGS: -fcompat=clang', '-fcompat=clang -unknown', '-unknown'):
            with self.subTest(flags=flags):
                path.write_text(f'// FLAGS: {flags}\nint n;\n')
                with self.assertRaises(ValueError) as caught:
                    list(sweep.fixtures(self.world.scope, [name]))
                self.assertIn(name, str(caught.exception))

    def test_force_each_profile_once_per_command(self):
        world = self.world
        world.cold, world.daemon = {}, {'YCXX_DAEMON': '1'}
        name = 'own/c23/selector.run.c'
        path = world.scope / name
        path.parent.mkdir(parents=True)
        blob = struct.pack('<16sHH44x', b'\x7fELF\x02\x01', 1, 62)

        def compile_case(args, cwd, env, timeout):
            if '-c' in args:
                self.obj.write_bytes(blob)
            return 0, b'', b''

        world.cxx.side_effect = compile_case
        for profile in (None, 'spec', 'gcc', 'clang'):
            selector = f' -fcompat={profile}' if profile else ''
            path.write_text(f'// FLAGS: -pedantic-errors{selector}\nint main(void) {{ return 0; }}\n')
            cases = list(sweep.fixtures(world.scope, [name]))
            self.assertEqual(cases, [(name, 'run', ['-pedantic-errors', '-nostdinc'], set(), profile)])
            for mode in ('spec', 'gcc', 'clang'):
                with self.subTest(profile=profile, mode=mode), patch('builtins.print'):
                    world.cxx.reset_mock()
                    result = sweep.run(world, X86, mode, cases)
                    self.assertEqual(world.cxx.call_count, 4)
                    self.assertEqual([r['stage'] for r in result['rows']], ['run-syntax', 'run-object'])
                    for i, row in enumerate(result['rows']):
                        self.assertEqual(row['fixture_profile'], profile)
                        for j, env in enumerate((world.cold, world.daemon)):
                            args, _, actual = world.cxx.call_args_list[2 * i + j].args
                            self.assertEqual(actual, env)
                            self.assertEqual(args, row['args'])
                            self.assertEqual([a for a in args if a.startswith('-fcompat=')], [f'-fcompat={mode}'])
                            self.assertIn('-pedantic-errors', args)
                            self.assertIn('-c' if i else '-fsyntax-only', args)
                        totals = result['summary']['own'][row['stage']]
                        self.assertEqual(totals['different_profile'], int(profile is not None and profile != mode))
                        self.assertEqual(totals['different_profile_failed'], 0)
                        self.assertEqual(totals['both'], 1)

    def test_profile_disagreements_preserve_raw_outcomes(self):
        world = self.world
        world.cold, world.daemon = {}, {'YCXX_DAEMON': '1'}
        profiles = ('clang', 'gcc', 'clang', 'gcc', 'spec', None)
        cases = [(f'own/c23/{i}.accept.c', 'accept', [], set(), p) for i, p in enumerate(profiles)]
        ok, fail = (0, b'', b''), (1, b'', ERROR)
        # First four disagree with the forced profile. Only the first passes identically.
        world.cxx.side_effect = [ok, ok, fail, fail, ok, (0, b'different', b''), ok, (-11, b'', b''),
                                 fail, fail, fail, fail]
        with patch('builtins.print'):
            result = sweep.run(world, X86, 'spec', cases)
        rows = result['rows']
        self.assertEqual([r['fixture_profile'] for r in rows], list(profiles))
        self.assertEqual([(r['cold']['outcome'], r['resident']['outcome'], r['identical']) for r in rows],
                         [('pass', 'pass', True), ('fail', 'fail', True), ('pass', 'pass', False),
                          ('pass', 'infrastructure', False), ('fail', 'fail', True), ('fail', 'fail', True)])
        self.assertEqual(rows[1]['cold']['stderr'], ERROR.decode())
        self.assertEqual(rows[2]['resident']['stdout'], 'different')
        self.assertEqual(rows[3]['resident']['status'], -11)
        self.assertEqual(result['summary']['own']['accept'],
                         dict(attempted=6, infrastructure=1, cold=3, resident=2, both=1, identical=4,
                              different_profile=4, different_profile_failed=3))
        self.assertEqual(result['summary']['wg14']['accept']['different_profile'], 0)
        self.assertEqual(result['summary']['own']['reject']['different_profile_failed'], 0)

    def measure(self, status, err, outcome, *, reject=True, target=X86, blob=None):
        action = ['-fsyntax-only', 'case.c'] if blob is None else ['-c', 'case.c', '-o', self.obj.name]
        args = [f'--target={target}', '-fcompat=spec', '-std=c23', '-ffreestanding', *action]

        def compile_case(*args, **kwargs):
            if blob:
                self.obj.write_bytes(blob)
            return status, b'', err

        self.world.cxx.side_effect = compile_case
        row, raw = sweep.measure(self.world, {}, args, self.expected if reject else set(), target, self.obj)
        self.assertEqual(row['outcome'], outcome, row)
        self.assertEqual(bool(row['issues']), outcome != 'pass', row)
        self.assertEqual(row['status'], status)
        self.assertEqual(row['stderr'], err.decode())
        self.assertEqual(row['sha256'], sha256(blob).hexdigest() if blob else None)
        self.assertEqual(raw, (status, b'', err, blob or b''))

    def test_exact_rejection(self):
        self.measure(1, ERROR, 'pass')
        self.measure(1, ERROR.replace(b':8:', b':9:'), 'fail')
        self.measure(1, ERROR + b'case.c:4:1: error: unexpected token\n', 'fail')
        self.measure(0, b'', 'fail')

    def test_infrastructure_cannot_satisfy_a_rejection(self):
        self.measure(1, b'case.c:3:8: error: no readable header was found in the include search path '
                        b'[pp.include_not_found]\n', 'infrastructure')
        self.measure(1, b'error: no input files\n', 'infrastructure')
        for status in (-11, 2):
            with self.subTest(status=status):
                self.measure(status, ERROR, 'infrastructure')

    def test_timeout_has_no_comparable_result(self):
        args = ['-fsyntax-only', 'case.c']
        self.world.cxx.side_effect = subprocess.TimeoutExpired(args, 60)
        row, raw = sweep.measure(self.world, {}, args, self.expected, X86, self.obj)
        self.assertEqual(row['outcome'], 'infrastructure')
        self.assertEqual(row['status'], 'timeout')
        self.assertTrue(row['issues'])
        self.assertIsNone(raw)

    def test_syntax_does_not_require_an_object(self):
        self.measure(0, b'', 'pass', reject=False)
        self.measure(1, ERROR, 'fail', reject=False)

    def test_first_profile_restart_is_checked_before_yield(self):
        world = self.world
        world.daemon = {'YCXX_DAEMON': '1'}
        world.pid = Mock(return_value=None)
        checks = []

        def warmup(*args, **kwargs):
            world.pid.return_value = 101
            return 0, b'', b''

        def restart(*args, **kwargs):
            world.pid.return_value = 202
            return {'rows': []}

        world.cxx.side_effect = warmup
        world.same_daemon = lambda label, pid: checks.append((label, pid, world.pid()))
        with patch.object(sweep, 'run', side_effect=restart) as run:
            next(sweep.run_matrix(world, []))
            run.assert_called_once()
        world.cxx.assert_called_once_with(['-nostdinc', '-fsyntax-only', 'warmup.c'],
                                          world.scope, world.daemon, timeout=60)
        self.assertEqual(checks, [('C23 cross', 101, 202)])

    def test_object_identity_and_freshness(self):
        # Minimal little-endian ELF64 ET_REL and Mach-O MH_OBJECT headers.
        x86 = struct.pack('<16sHH44x', b'\x7fELF\x02\x01', 1, 62)
        arm = struct.pack('<16sHH44x', b'\x7fELF\x02\x01', 1, 183)
        darwin = struct.pack('<IIII16x', 0xfeedfacf, 0x0100000c, 0, 1)
        intel_mach = struct.pack('<IIII16x', 0xfeedfacf, 0x01000007, 0, 1)
        for target, correct, wrong in ((X86, x86, arm), (ARM, arm, x86), (DARWIN, darwin, intel_mach)):
            with self.subTest(target=target):
                self.measure(0, b'', 'pass', reject=False, target=target, blob=correct)
                # The previous valid result must not count when the compiler writes nothing.
                self.measure(0, b'', 'fail', reject=False, target=target, blob=b'')
                self.measure(0, b'', 'fail', reject=False, target=target, blob=wrong)
