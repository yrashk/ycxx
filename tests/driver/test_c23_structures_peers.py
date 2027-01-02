"""Independent #4857 matrix controls. No compiler, linker, program or daemon is launched."""
from collections import Counter
from contextlib import redirect_stdout
from hashlib import sha256
from io import StringIO
from itertools import product
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'daemon'))
try:
    import c23_procedural_peers as peers
    import c23_structures_peers as gate
finally:
    sys.path.pop(0)


RECORDS = {
    'value_bit_fields': ('values.run.c', 'values.h'),
    'array_transport': ('transport.run.c', 'provider.h'),
    'pointer_transport': ('transport.run.c', 'provider.h'),
    'nested_transport': ('transport.run.c', 'provider.h'),
    'union_transport': ('transport.run.c', 'provider.h'),
    'union_bit_fields': ('union.run.c', 'access.h'),
    'record_factory_callback': ('factory.run.c', 'factory.h'),
    'bool_bit_fields': ('bool.run.c', 'access.h'),
    'record_call_init': ('read.run.c', 'read.h'),
    'record_call_assign': ('assign.run.c', 'assign.h'),
    'record_call_arg': ('dispatch.run.c', 'dispatch.h'),
    'record_call_return': ('forward.run.c', 'forward.h'),
}
CALLBACKS = {
    'callback-storage': ('mixed.run.c', 'provider.h', 'checks.h'),
    'linked-callbacks': ('mixed.run.c', 'provider.h', 'checks.h'),
    'callback-parameter-bounds': ('mixed.run.c', 'provider.h', 'checks.h'),
    'wide-record-callbacks': ('dispatch.run.c', 'dispatch.h', 'caller.h', 'handlers.h'),
}
STACK = {
    'after8-c': ('provider.c', 'caller8.cpp', 'provider.h', 'caller8.h'),
    'after8-cpp': ('provider.cpp', 'caller8.c', 'provider.h', 'caller8.h'),
    'after9-c': ('provider.c', 'caller9.cpp', 'provider.h', 'caller9.h'),
    'after9-cpp': ('provider.cpp', 'caller9.c', 'provider.h', 'caller9.h'),
}
SUITES = {
    'record': (RECORDS, 48, 576),
    'callback': (CALLBACKS, 16, 192),
    'short-enum': ({'short_enum_exchange': ('provider.run.c',)}, 4, 48),
    'stack': (STACK, 32, 192),
}
KEY = 'peer opt kind name wide provider consumer profile mode'.split()
HOSTS = [('linux', 'x86_64', 'x86_64-pc-linux-gnu', '23.1.6'),
         ('linux', 'aarch64', 'aarch64-unknown-linux-gnu', '23.1.8'),
         ('darwin', 'arm64', 'arm64-apple-darwin', '23.1.5')]


def expected(suite, peers_only):
    names = SUITES[suite][0] if suite else 'list tree hash ring evaluator machine sort mixed'.split()
    for peer, opt in product(('gcc', 'clang'), ('-O0', '-O2')):
        for name in names:
            yield peer, opt, 'peer', name, False, peer, peer, '', 'peer'
            if suite == 'stack':
                other = 'gcc' if peer == 'clang' else 'clang'
                yield peer, opt, 'peer', name, False, peer, other, '', 'peer'
        if not suite:
            yield peer, opt, 'wide', 'mixed', True, peer, peer, '', 'peer'
        if not peers_only:
            variants = [(n, False) for n in names] if suite else [('mixed', False), ('mixed', True)]
            for (name, wide), profile, pair, mode in product(
                    variants, ('spec', 'gcc', 'clang'), ((peer, 'ycxx'), ('ycxx', peer)), ('cold', 'resident')):
                yield peer, opt, 'abi', name, wide, *pair, profile, mode


class RecordAbiPeers(unittest.TestCase):
    def sweep(self, host=HOSTS[0], *, suite='record', peers_only=False, clang=None, fault=None):
        system, machine, target, pin = host
        capture = StringIO()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            driver = root / 'ycxx'
            driver.write_bytes(b'driver')
            world = SimpleNamespace(scope=root, ycxx=str(driver), driver=str(driver), cold={}, daemon={'resident': 'yes'},
                                    pid=Mock(return_value=41), same_daemon=Mock())
            seen = []
            # #4999. Simulate runtime results from the compiler commands,
            # independently of the names and expectations in the report.
            makers = {}
            programs = {}
            darwin_stack = suite == 'stack' and system == 'darwin'

            def fake(args, work, env=None):
                if '-fsyntax-only' in args:
                    self.assertEqual(args, ['--target=' + target, '-nostdinc', '-fsyntax-only', 'warmup.c'])
                    self.assertIs(env, world.daemon)
                    return 0, b'', b''
                if env is not None:
                    seen.append(env is world.daemon)
                if fault == 'restart' and env is world.daemon:
                    world.pid.return_value = 42
                if fault == 'replace':
                    driver.write_bytes(b'changed')
                if '-o' in args:
                    output = args[args.index('-o') + 1]
                    if suite == 'stack':
                        if output == 'program':
                            objects = [makers[Path(work) / obj] for obj in args[-4:-2]]
                            pair = tuple(name for name, _ in objects)
                            profile = next((mode for _, mode in objects if mode), '')
                            programs[Path(work)] = pair, profile
                            if fault in ((*pair, 'link'), (*pair, 'link', profile)):
                                return 1, b'', b'link failed'
                        elif output.endswith('.o'):
                            maker = 'clang' if 'clang' in Path(args[0]).name else 'gcc'
                            profile = next((a.split('=')[1] for a in args[1:] if a.startswith('-fcompat=')), '')
                            makers[Path(work) / output] = ('ycxx' if env is not None else maker, profile)
                    if fault == 'timeout' and output == 'observer.o':
                        raise subprocess.TimeoutExpired(args, 60, stderr=b'compile timeout')
                    if fault == 'link' and output == 'program':
                        return 1, b'', b'link failed'
                    data = b'different' if fault == output and env is world.daemon else output.encode()
                    (Path(work) / output).write_bytes(data)
                elif fault in (42, 129) and list(args) == ['./program']:
                    return fault, b'', b''
                elif suite == 'stack' and list(args) == ['./program']:
                    pair, profile = programs[Path(work)]
                    if isinstance(fault, tuple) and fault[:2] == pair and fault[3:] in ((), (profile,)):
                        return fault[2], b'', b''
                    # #5033. Only measured GCC disagreements qualify during capture.
                    if darwin_stack and pair.count('gcc') == 1:
                        if 'ycxx' in pair and profile in ('spec', 'clang'):
                            return 62, b'', b''
                        if 'clang' in pair and (clang or pin) == '23.1.5':
                            return 62, b'', b''
                elif fault == 'run':
                    return 0, b'unexpected output', b''
                return 0, b'', b''

            world.cxx = lambda args, cwd, env, timeout: fake(args, cwd, env)

            def external(args, *, cwd, **kwargs):
                return subprocess.CompletedProcess(args, *fake(args, cwd))

            def banner(exe):
                if exe == str(driver):
                    return 'YCXX'
                if darwin_stack and 'clang' not in exe:
                    return f'{Path(exe).name}-16 (Homebrew GCC 16.2.0) 16.2.0'
                return 'clang version ' + (clang or pin) if 'clang' in exe else 'gcc 16.2.0'

            with (patch.object(sys, 'platform', system), patch.object(gate.platform, 'machine', return_value=machine),
                  patch.dict(os.environ, {'GITHUB_SHA': 'a' * 40, 'YCXX_GCC': 'gcc', 'YCXX_GXX': 'g++',
                                          'YCXX_CLANG': 'clang', 'YCXX_CLANGXX': 'clang++'}),
                  patch.object(peers.shutil, 'which', side_effect=lambda name: str(root / name)),
                  patch.object(peers, 'version', side_effect=banner), patch.object(gate, 'version', side_effect=banner),
                  patch.object(peers, 'gcc_version', return_value='16.2.1' if fault == 'gcc' else '16.2.0'),
                  patch.object(subprocess, 'run', side_effect=external), patch.object(gate, 'failures', []),
                  redirect_stdout(capture)):
                ok = gate.matrix(None if peers_only else world, root, peers_only,
                                 suite == 'record', suite == 'callback', suite == 'short-enum', suite == 'stack')
            if ok and not peers_only:
                world.same_daemon.assert_called_once_with('C structures peer matrix', 41)
                self.assertEqual(seen.count(True), seen.count(False))
                self.assertGreater(seen.count(True), 0)
        return ok, [json.loads(line) for line in capture.getvalue().splitlines()]

    def test_native_abi_cli(self):
        for suite in SUITES:
            with self.subTest(suite=suite):
                self.check_cli(suite)

    def check_cli(self, suite):
        # Exercise the real argument parser and peer-only path without loading local pins.
        output = StringIO()
        with (patch.object(sys, 'argv', [gate.__file__, f'--{suite}-abi', '--peers-only']),
              patch.object(sys, 'path', sys.path.copy()), patch.object(sys, 'platform', 'linux'),
              patch.object(gate.platform, 'machine', return_value='x86_64'),
              patch('tests.driver.toolchain.load_toolchains_env') as load,
              patch.object(peers, 'peer_driver', side_effect=ValueError('pin mismatch')),
              patch.object(subprocess, 'run', side_effect=AssertionError('unexpected command')),
              redirect_stdout(output), self.assertRaises(SystemExit) as exit_status):
            runpy.run_path(gate.__file__, run_name='__main__')
        load.assert_called_once_with()
        self.assertEqual(exit_status.exception.code, 1)
        rows = [json.loads(line) for line in output.getvalue().splitlines()]
        self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected(suite, True))
        self.assertTrue(all(r['error'] == 'pin mismatch' for r in rows))

    def test_exact_matrix(self):
        for suite, peers_only in product((None, *SUITES), (False, True)):
            with self.subTest(suite=suite, peers_only=peers_only):
                ok, rows = self.sweep(suite=suite, peers_only=peers_only)
                self.assertTrue(ok)
                keys = [tuple(row[k] for k in KEY) for row in rows]
                self.assertEqual(len(keys), len(set(keys)))
                self.assertCountEqual(keys, expected(suite, peers_only))
                totals = dict(peer=32, wide=4, abi=96)
                if suite:
                    _, controls, mixed = SUITES[suite]
                    totals = dict(peer=controls, abi=mixed)
                if peers_only:
                    del totals['abi']
                self.assertEqual(Counter(r['kind'] for r in rows), totals)
                self.assertTrue(all(r['passed'] and ('commands' in r) == bool(suite) for r in rows))

    def test_native_commands_and_receipts(self):
        for suite, host in product(SUITES, HOSTS):
            with self.subTest(suite=suite, host=host):
                ok, rows = self.sweep(host, suite=suite)
                self.assertTrue(ok)
                darwin = host[0] == 'darwin'
                for r in rows:
                    self.assertEqual(r['target'], host[2])
                    self.assertEqual(r['revision'], 'a' * 40)
                    provider, *headers = SUITES[suite][0][r['name']]
                    consumer = 'observer.cpp'
                    base = gate.CORPUS.parent / 'expressions' / r['name']
                    status = dict.fromkeys(r['commands'], 0)
                    if suite == 'stack':
                        consumer, *headers = headers
                        if r['kind'] == 'peer':
                            measured = darwin and r['provider'] != r['consumer']
                        else:
                            measured = darwin and r['peer'] == 'gcc' and r['profile'] in ('spec', 'clang')
                        self.assertEqual(r['passed'], not measured)
                        if measured:
                            self.assertEqual(r['expected_stack_status'], 62)
                            self.assertEqual(r['stack_mismatches'],
                                             ['between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end'])
                            status['run'] = 62
                        else:
                            self.assertNotIn('expected_stack_status', r)
                            self.assertEqual(r['stack_mismatches'], [])
                        base = Path(gate.__file__).with_name('c23_packed')
                    sources = (provider, consumer, *headers, 'api.h')
                    self.assertEqual(r['inputs'], {s: sha256((base / s).read_bytes()).hexdigest() for s in sources})
                    commands = r['commands']
                    self.assertEqual(set(commands), {provider, consumer, 'link', 'run'})
                    self.assertEqual(commands['run'], ['./program'])
                    objects = tuple(Path(s).stem + '.o' for s in (provider, consumer))
                    self.assertEqual(r['objects'], {obj: sha256(obj.encode()).hexdigest() for obj in objects})
                    self.assertEqual(r['sha256'], sha256(b'program').hexdigest())
                    self.assertEqual(commands['link'][-4:], [*objects, '-o', 'program'])
                    self.assertEqual(r['status'], status)
                    if r['kind'] == 'abi':
                        self.assertEqual(r['compiler_sha256'], sha256(b'driver').hexdigest())
                    if r['mode'] == 'resident':
                        self.assertEqual(r['pid'], 41)
                    for src, role in ((provider, 'provider'), (consumer, 'consumer'), ('link', 'consumer')):
                        cmd, compiler = commands[src], r[role]
                        ycxx = compiler == 'ycxx'
                        cpp = (consumer if src == 'link' else src).endswith('.cpp')
                        if src != 'link':
                            self.assertEqual(cmd[-4:], ['-c', src, '-o', Path(src).stem + '.o'])
                        executable = 'ycxx' if ycxx else {'gcc': ('gcc', 'g++'), 'clang': ('clang', 'clang++')}[compiler][cpp]
                        self.assertEqual(Path(cmd[0]).name, executable)
                        if ycxx:
                            self.assertEqual(cmd[1:5], ['cxx', '--target=' + host[2], '-nostdinc', '-fcompat=' + r['profile']])
                        else:
                            self.assertFalse(any(a.startswith('-fcompat=') for a in cmd))
                            if src != 'link':
                                self.assertIn(r['opt'], cmd)
                                self.assertIn('-std=c++26' if cpp else '-std=c23', cmd)
                                self.assertIn('-pedantic-errors', cmd)
                        self.assertEqual('-fno-addrsig' in cmd, compiler == 'clang' and not darwin and src != 'link')
                        self.assertEqual('-no-pie' in cmd, not ycxx and not darwin and src == 'link')
                        self.assertEqual('-nostdlib' in cmd, ycxx and not darwin and src == 'link')

    def test_darwin_stack_evidence_is_version_specific(self):
        for version, count in (('23.1.5', 80), ('23.1.8', 64)):
            with self.subTest(version=version):
                ok, rows = self.sweep(HOSTS[2], suite='stack', clang=version)
                self.assertTrue(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('stack', False))
                self.assertEqual(sum(not r['passed'] for r in rows), count)
                for row in rows:
                    pair = {row['provider'], row['consumer']}
                    if pair == {'gcc', 'ycxx'}:
                        measured = row['profile'] in ('spec', 'clang')
                    else:
                        measured = version == '23.1.5' and pair == {'gcc', 'clang'}
                    self.assertEqual(row['status']['run'], 62 if measured else 0)
                    self.assertEqual(row['passed'], not measured)
                    self.assertEqual(row.get('expected_stack_status'), 62 if measured else None)

    def test_capture_rejects_unmeasured_gcc_profile_mismatches(self):
        # Even the familiar mask is unmeasured in both YCXX-gcc vs Clang directions.
        for pair in (('ycxx', 'clang'), ('clang', 'ycxx')):
            with self.subTest(pair=pair):
                ok, rows = self.sweep(HOSTS[2], suite='stack', fault=(*pair, 62, 'gcc'))
                self.assertFalse(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('stack', False))
                affected = [r for r in rows if (r['provider'], r['consumer']) == pair and r['profile'] == 'gcc']
                self.assertEqual(len(affected), 16)
                self.assertEqual(sum(not r['passed'] for r in rows), 96)
                for r in affected:
                    self.assertFalse(r['passed'])
                    self.assertNotIn('expected_stack_status', r)
                    self.assertEqual(r['status']['run'], 62)
                    self.assertEqual(r['stack_mismatches'],
                                     ['between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end'])

    def test_stack_gate_rejects_unmeasured_outcomes(self):
        for host, clang, fault in (
                (HOSTS[2], None, ('gcc', 'clang', 0)),
                (HOSTS[2], None, ('clang', 'gcc', 42)),
                (HOSTS[2], None, ('gcc', 'ycxx', 0)),
                (HOSTS[2], None, ('ycxx', 'gcc', 61)),
                (HOSTS[2], None, ('gcc', 'ycxx', 'link')),
                (HOSTS[2], None, ('gcc', 'gcc', 62)),
                (HOSTS[2], None, ('ycxx', 'clang', 62)),
                (HOSTS[2], None, ('gcc', 'ycxx', 62, 'gcc')),
                (HOSTS[2], None, ('ycxx', 'gcc', 0, 'spec')),
                (HOSTS[2], None, ('clang', 'ycxx', 42, 'gcc')),
                (HOSTS[2], None, ('ycxx', 'clang', 'link', 'gcc')),
                (HOSTS[2], '23.1.8', ('ycxx', 'clang', 62, 'gcc')),
                (HOSTS[2], '23.1.8', ('gcc', 'clang', 62)),
                (HOSTS[0], None, ('gcc', 'ycxx', 62)),
                (HOSTS[1], None, ('clang', 'gcc', 62))):
            with self.subTest(host=host, clang=clang, fault=fault):
                peers_only = 'ycxx' not in fault
                ok, rows = self.sweep(host, suite='stack', peers_only=peers_only, clang=clang, fault=fault)
                self.assertFalse(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('stack', peers_only))
                affected = [r for r in rows if (r['provider'], r['consumer']) == fault[:2]
                            and fault[3:] in ((), (r['profile'],))]
                self.assertTrue(affected)
                step, code = ('link', 1) if fault[2] == 'link' else ('run', fault[2])
                for row in affected:
                    self.assertEqual(row['status'][step], code)

    def test_stack_runtime_mismatches_keep_receipts(self):
        for status, mismatches in ((42, ['between', 'last.a[1]', 'end']), (129, ['p1'])):
            with self.subTest(status=status):
                ok, rows = self.sweep(suite='stack', fault=status)
                self.assertFalse(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('stack', False))
                for row in rows:
                    self.assertFalse(row['passed'])
                    self.assertEqual(row['status']['run'], status)
                    self.assertEqual(row['stack_mismatches'], mismatches)
                    provider, consumer, *_ = STACK[row['name']]
                    objects = [Path(src).stem + '.o' for src in (provider, consumer)]
                    self.assertEqual(row['objects'], {obj: sha256(obj.encode()).hexdigest() for obj in objects})
                    self.assertEqual(row['sha256'], sha256(b'program').hexdigest())
                    if row['kind'] == 'abi':
                        self.assertEqual(row['compiler_sha256'], sha256(b'driver').hexdigest())
                    if row['mode'] == 'resident':
                        self.assertEqual(row['pid'], 41)

    def test_duplicate_replacing_missing_case_fails(self):
        original = gate.cases

        def repeat(*args):
            rows = list(original(*args))
            rows[1] = rows[0]
            return rows

        with patch.object(gate, 'cases', side_effect=repeat):
            ok, rows = self.sweep(peers_only=True)
        self.assertFalse(ok)
        self.assertEqual(len(rows), 48)
        self.assertEqual([r['error'] for r in rows if not r['passed']], ['duplicate matrix case'] * 4)

    def test_failures_keep_denominator(self):
        for fault in ('timeout', 'link', 'run', 'restart', 'values.run.o', 'program', 'replace'):
            with self.subTest(fault=fault):
                ok, rows = self.sweep(fault=fault)
                self.assertFalse(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('record', False))
                failed = [r for r in rows if not r['passed']]
                if fault != 'replace':
                    self.assertTrue(failed)
                    self.assertTrue(all(r['error'] for r in failed))
                if fault == 'timeout':
                    self.assertEqual(failed[0]['diagnostics']['observer.cpp']['stderr'], 'compile timeout')
                if fault in ('restart', 'values.run.o', 'program'):
                    self.assertEqual({r['mode'] for r in failed}, {'resident'})

    def test_linux_record_clang_patch_receipts(self):
        for host in HOSTS[:2]:
            with self.subTest(host=host):
                ok, rows = self.sweep(host, peers_only=True, clang='23.1.9')
                self.assertTrue(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected('record', True))
                for row in rows:
                    if row['peer'] == 'clang':
                        self.assertTrue(row['passed'])
                        self.assertEqual(row['target'], host[2])
                        self.assertEqual(row['versions'], {'c': 'clang version 23.1.9', 'c++': 'clang version 23.1.9'})

    def test_linux_record_clang_patch_boundaries(self):
        for suite, host, clang in (('record', HOSTS[0], '23.1.10'), ('record', HOSTS[1], '23.1.90'),
                                     ('record', HOSTS[2], '23.1.9'), (None, HOSTS[0], '23.1.9')):
            with self.subTest(suite=suite, host=host, clang=clang):
                ok, rows = self.sweep(host, suite=suite, peers_only=True, clang=clang)
                self.assertFalse(ok)
                self.assertCountEqual([tuple(r[k] for k in KEY) for r in rows], expected(suite, True))
                for row in rows:
                    self.assertEqual(row['passed'], row['peer'] == 'gcc')
                    if row['peer'] == 'clang':
                        self.assertIn('clang version ' + clang, row['error'])

    def test_profile_specific_pins(self):
        for suite, host, clang, fault in ((None, HOSTS[0], '23.1.8', None), ('record', HOSTS[0], '23.1.5', None),
                                            ('record', HOSTS[2], '23.1.6', None), ('record', HOSTS[0], None, 'gcc')):
            with self.subTest(suite=suite, host=host, clang=clang, fault=fault):
                ok, rows = self.sweep(host, suite=suite, peers_only=True, clang=clang, fault=fault)
                self.assertFalse(ok)
                self.assertEqual({r['peer'] for r in rows if not r['passed']}, {'gcc' if fault else 'clang'})
