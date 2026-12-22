"""Fault injection for the Miniz evidence gate, without compilers or external inputs."""

from contextlib import redirect_stdout
import io
import itertools
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'daemon'))
try:
    import c23_miniz as gate
finally:
    sys.path.pop(0)


# by design: the matrix reads the resident process's VmHWM from Linux procfs.
@unittest.skipUnless(sys.platform == 'linux', 'requires Linux procfs')
class MinizEvidence(unittest.TestCase):
    def matrix(self, fault=None):
        # Keep the real stage scheduling, trace parser, comparisons and exit verdict.
        # Replace the compiler with deterministic files and synthetic Build traces.
        codecs = gate.codecs
        world = SimpleNamespace(ycxx='unused', pid=os.getpid)
        if fault == 'daemon':
            world.pid = iter((os.getpid(), None)).__next__

        def simulate(work, world, attempt, compile_one):
            def compile_stub(row, flags, output=None, lang='c', traced=False):
                if output is None:
                    return
                stage = row['stage']
                target = row['profile'] == 'gcc' and row['mode'] == 'resident'
                if stage == 'native-object' and fault == 'unavailable':
                    raise ValueError('unavailable provider')
                if '-c' in flags:
                    data = (row['profile'] + output).encode()
                    if target and output == 'miniz_tdef.c.o' and (
                            fault == 'mismatch' or (fault == 'replay' and traced)):
                        data += b'ignored object metadata'
                else:
                    # Linker drops the metadata, so the image remains identical.
                    data = (work / 'edit.h').read_bytes()
                    if target and fault == 'restore-image' and stage == 'restore':
                        data += b'changed'
                    if target and fault == 'disk' and stage == 'edit':
                        (work / 'miniz.c.o').write_bytes(b'changed')
                (work / output).write_bytes(data)
                row['sha256'] = gate.digest(work / output)
                if traced:
                    reuse = stage in ('repeat', 'provider-reuse')
                    if target and fault == stage:
                        reuse = not reuse
                    events = [dict(id=1, kind='Build', parent=0, outcome='reused' if reuse else 'executed')]
                    cutoff = target and fault == stage + '-cutoff'
                    if cutoff:
                        events.append(dict(id=2, kind='Tu', parent=1, outcome='cutoff'))
                    gate.trace([
                        *events,
                        dict(summary=dict(executed=int(not reuse), reused=int(reuse),
                                          cutoff=int(cutoff), events=len(events))),
                        dict(exit_status=0, diagnostics=''),
                    ], 0, row)

            codecs(work, world, attempt, compile_stub)

        capture = io.StringIO()
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / 'src').mkdir()
            (work / 'edit.h').write_text('#define MINIZ_CASE_SUCCESS 0\n')
            with (patch.object(gate, 'prepare', return_value={}),
                  patch.object(gate, 'version', return_value='test'),
                  patch.object(gate, 'codecs', simulate),
                  patch.object(gate, 'execute', lambda *args: None),
                  redirect_stdout(capture)):
                passed = gate.matrix(work, SimpleNamespace(stock=False), world)
        rows = [json.loads(line) for line in capture.getvalue().splitlines()]
        self.assertEqual(passed, fault is None)
        self.totals = rows[-1]['totals']
        pairs = [r for r in rows if r.get('stage') == 'provider-pair']
        self.assertCountEqual([(r['profile'], r['root']) for r in pairs],
                              itertools.product(('spec', 'gcc', 'clang'),
                                                ('miniz.c', 'miniz_tdef.c', 'miniz_tinfl.c')))
        replays = [r for r in rows if r.get('stage') == 'provider-reuse']
        self.assertCountEqual([(r['profile'], r['lang'], r['provider']) for r in replays],
                              itertools.product(('spec', 'gcc', 'clang'), ('c', 'cpp'),
                                                ('miniz.c', 'miniz_tdef.c', 'miniz_tinfl.c')))
        return pairs

    def test_all_pairs_and_replays(self):
        pairs = self.matrix()
        for row in pairs:
            self.assertEqual(row['cold_sha256'], row['resident_sha256'])
        self.assertEqual(self.totals['provider-reuse'], [18, 18])
        for stage in ('edit', 'repeat', 'restore'):
            self.assertEqual(self.totals[stage], [6, 6])

    def test_object_mismatch_survives_identical_linked_images(self):
        pairs = self.matrix('mismatch')
        self.assertEqual(self.totals['native-object'], [18, 18])
        self.assertEqual(self.totals['native-consumer'], [12, 12])
        self.assertEqual(self.totals['provider-pair'], [8, 9])
        failed, = [row for row in pairs if not row['passed']]
        self.assertEqual((failed['profile'], failed['root']), ('gcc', 'miniz_tdef.c'))
        self.assertNotEqual(failed['cold_sha256'], failed['resident_sha256'])

    def test_missing_objects_keep_denominators(self):
        self.matrix('unavailable')
        for stage, count in [('native-object', 18), ('provider-pair', 9), ('native-consumer', 12),
                             ('native-encode', 48), ('native-cross', 768), ('provider-reuse', 18),
                             ('edit', 6), ('repeat', 6), ('restore', 6)]:
            self.assertEqual(self.totals[stage], [0, count], stage)

    def test_lost_daemon(self):
        self.matrix('daemon')
        self.assertEqual(self.totals['daemon-memory'], [0, 1])
        self.assertEqual(self.totals['native-cross'], [768, 768])

    def test_wrong_build_outcomes(self):
        for stage in ('edit', 'repeat', 'provider-reuse', 'restore'):
            with self.subTest(stage=stage):
                self.matrix(stage)
                count = 18 if stage == 'provider-reuse' else 6
                self.assertEqual(self.totals[stage], [count * 2 // 3, count])

    def test_reused_build_with_cutoff_dependency(self):
        for stage, totals in [('repeat', [4, 6]), ('provider-reuse', [12, 18])]:
            with self.subTest(stage=stage):
                self.matrix(stage + '-cutoff')
                self.assertEqual(self.totals[stage], totals)

    def test_changed_files_despite_correct_trace(self):
        for fault, stage in [('replay', 'provider-reuse'), ('disk', 'edit'), ('restore-image', 'restore')]:
            with self.subTest(fault=fault):
                self.matrix(fault)
                ok, total = self.totals[stage]
                self.assertLess(ok, total)


if __name__ == '__main__':
    unittest.main()
