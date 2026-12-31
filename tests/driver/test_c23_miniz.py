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


PROVIDER_STAGES = ('provider-validation', 'provider-reuse')
# Independent of the parser's table. docs/TRACE.md lists these query outcomes.
OUTCOMES = ('executed', 'cutoff', 'verified', 'reused', 'durable', 'input',
            'recomputed', 'waited', 'failed', 'stopped')


def records(events, summary):
    return [*events, dict(summary=summary), dict(exit_status=0, diagnostics='')]


class MinizTrace(unittest.TestCase):
    def test_each_count_is_required_and_exact(self):
        root = dict(id=1, kind='Build', parent=0, outcome='reused')
        counts = dict.fromkeys(OUTCOMES, 0)
        counts.update(reused=1, events=1)
        gate.trace(records([root], counts), 0, {})
        for key, value in counts.items():
            for fault in ('missing', 'boolean', 'mismatch'):
                with self.subTest(key=key, fault=fault):
                    summary = counts.copy()
                    if fault == 'missing':
                        del summary[key]
                    elif fault == 'boolean':
                        summary[key] = bool(value)
                    else:
                        summary[key] += 1
                    with self.assertRaises(ValueError):
                        gate.trace(records([root], summary), 0, {})

    def test_each_outcome_matches_its_own_events(self):
        events = [dict(id=1, kind='Build', parent=0, outcome='executed')]
        events.extend(dict(id=i, kind='Tu', parent=1, outcome=name)
                      for i, name in enumerate(OUTCOMES, 2))
        counts = dict.fromkeys(OUTCOMES, 1)
        counts.update(executed=2, events=len(events))
        gate.trace(records(events, counts), 0, {})
        # Preserve both the number of events and the sum of all outcome counts.
        for key in OUTCOMES:
            with self.subTest(key=key):
                summary = counts.copy()
                summary[key] -= 1
                summary['verified' if key == 'reused' else 'reused'] += 1
                with self.assertRaises(ValueError):
                    gate.trace(records(events, summary), 0, {})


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
                    if target and output == 'miniz_tdef.c.o' and fault in ('mismatch', stage + '-after'):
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
                    outcome = 'executed'
                    if stage == 'provider-validation' and row['lang'] == 'c':
                        outcome = 'verified'
                    elif stage in ('repeat', *PROVIDER_STAGES):
                        outcome = 'reused'
                    if target and fault == stage:
                        outcome = 'reused' if outcome == 'executed' else 'executed'
                    if target and fault == stage + '-verified':
                        outcome = 'verified'
                    if target and fault == stage + '-unknown-root':
                        outcome = 'unknown'
                    events = [dict(id=1, kind='Build', parent=0, outcome=outcome)]
                    if outcome == 'verified' and not (target and fault == stage + '-no-hit'):
                        events.append(dict(id=2, kind='Tu', parent=1, outcome='reused'))
                    for dependency in ('cutoff', 'executed', 'unknown'):
                        if target and fault in (stage + '-' + dependency, stage + '-hide-' + dependency):
                            events.append(dict(id=len(events) + 1, kind='Tu', parent=1, outcome=dependency))
                    counts = dict.fromkeys(OUTCOMES, 0)
                    for event in events:
                        key = event['outcome']
                        if target and fault == stage + '-hide-' + key:
                            key = 'reused'
                        counts[key] = counts.get(key, 0) + 1
                    if target and fault == stage + '-empty':
                        counts['reused'] = 0
                    summary = dict(**counts, events=len(events))
                    if target and fault == stage + '-null-summary':
                        summary = None
                    if target and fault == stage + '-list-summary':
                        summary = [summary]
                    if target and fault == stage + '-missing-id':
                        # A parser skipping id-less records would see matching totals.
                        events.append(dict(kind='Tu', parent=1, outcome='executed'))
                    gate.trace(records(events, summary), 0, row)

            def inject(stage, action, **fields):
                # Corrupt just one request and restore its input before the next
                # attempt, so a later comparison cannot mask a missing check.
                if (stage in PROVIDER_STAGES and fields['profile'] == 'gcc'
                        and fields['provider'] == 'miniz_tdef.c'
                        and fault in (stage + '-before', stage + '-after')):
                    obj = work / 'miniz_tdef.c.o'
                    original = obj.read_bytes()
                    try:
                        if fault == stage + '-before':
                            obj.write_bytes(b'changed')
                        return attempt(stage, action, **fields)
                    finally:
                        obj.write_bytes(original)
                return attempt(stage, action, **fields)

            codecs(work, world, inject, compile_stub)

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
        validations = [i for i, row in enumerate(rows) if row.get('stage') == 'provider-validation']
        keys = ('profile', 'lang', 'provider')
        self.assertCountEqual([tuple(rows[i][k] for k in keys) for i in validations],
                              itertools.product(('spec', 'gcc', 'clang'), ('c', 'cpp'),
                                                ('miniz.c', 'miniz_tdef.c', 'miniz_tinfl.c')))
        self.assertEqual([i + 1 for i in validations],
                         [i for i, row in enumerate(rows) if row.get('stage') == 'provider-reuse'])
        for i in validations:
            validation, replay = rows[i:i + 2]
            self.assertEqual([validation[k] for k in keys], [replay[k] for k in keys])
            if fault is None:
                self.assertEqual(validation['root'], 'verified' if validation['lang'] == 'c' else 'reused')
                self.assertEqual(replay['root'], 'reused')
                for row in (validation, replay):
                    self.assertEqual((row['executed'], row['cutoff']), (0, 0))
                    self.assertGreater(row['reused'], 0)
        return pairs

    def test_all_pairs_and_replays(self):
        pairs = self.matrix()
        for row in pairs:
            self.assertEqual(row['cold_sha256'], row['resident_sha256'])
        for stage in PROVIDER_STAGES:
            self.assertEqual(self.totals[stage], [18, 18])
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
                             ('native-encode', 48), ('native-cross', 768),
                             ('provider-validation', 18), ('provider-reuse', 18),
                             ('edit', 6), ('repeat', 6), ('restore', 6)]:
            self.assertEqual(self.totals[stage], [0, count], stage)

    def test_lost_daemon(self):
        self.matrix('daemon')
        self.assertEqual(self.totals['daemon-memory'], [0, 1])
        self.assertEqual(self.totals['native-cross'], [768, 768])

    def test_wrong_build_outcomes(self):
        for stage in ('edit', 'repeat', *PROVIDER_STAGES, 'restore'):
            with self.subTest(stage=stage):
                self.matrix(stage)
                count = 18 if stage in PROVIDER_STAGES else 6
                self.assertEqual(self.totals[stage], [count * 2 // 3, count])

    def test_validation_requires_a_known_build_outcome(self):
        self.matrix('provider-validation-unknown-root')
        self.assertEqual(self.totals['provider-validation'], [12, 18])
        self.assertEqual(self.totals['provider-reuse'], [18, 18])

    def test_verified_is_not_immediate_reuse(self):
        for stage, totals in [('repeat', [4, 6]), ('provider-reuse', [12, 18])]:
            with self.subTest(stage=stage):
                self.matrix(stage + '-verified')
                self.assertEqual(self.totals[stage], totals)

    def test_trace_counts(self):
        for stage, fault in itertools.product(('repeat', *PROVIDER_STAGES), ('cutoff', 'executed', 'empty')):
            with self.subTest(stage=stage, fault=fault):
                self.matrix(stage + '-' + fault)
                self.assertEqual(self.totals[stage], [4, 6] if stage == 'repeat' else [12, 18])

    def test_unknown_child_with_its_own_summary_key(self):
        self.matrix('provider-reuse-unknown')
        self.assertEqual(self.totals['provider-reuse'], [12, 18])

    def test_verified_validation_still_requires_reuse(self):
        self.matrix('provider-validation-no-hit')
        self.assertEqual(self.totals['provider-validation'], [15, 18])
        self.assertEqual(self.totals['provider-reuse'], [18, 18])

    def test_malformed_traces_keep_denominators(self):
        stages = ('repeat', *PROVIDER_STAGES)
        faults = ('hide-executed', 'hide-cutoff', 'hide-unknown', 'null-summary',
                  'list-summary', 'missing-id')
        for stage, fault in itertools.product(stages, faults):
            with self.subTest(stage=stage, fault=fault):
                self.matrix(stage + '-' + fault)
                for phase in stages:
                    count = 6 if phase == 'repeat' else 18
                    passed = count * 2 // 3 if phase == stage else count
                    self.assertEqual(self.totals[phase], [passed, count])
                self.assertEqual(self.totals['restore'], [6, 6])
                self.assertEqual(self.totals['native-cross'], [768, 768])

    def test_provider_bytes(self):
        for stage, when in itertools.product(PROVIDER_STAGES, ('before', 'after')):
            with self.subTest(stage=stage, when=when):
                self.matrix(stage + '-' + when)
                for phase in PROVIDER_STAGES:
                    self.assertEqual(self.totals[phase], [16 if phase == stage else 18, 18])

    def test_changed_files_despite_correct_trace(self):
        for fault, stage in [('disk', 'edit'), ('restore-image', 'restore')]:
            with self.subTest(fault=fault):
                self.matrix(fault)
                ok, total = self.totals[stage]
                self.assertLess(ok, total)


if __name__ == '__main__':
    unittest.main()
