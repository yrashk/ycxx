"""Check native ABI case enumeration without invoking any tools or starting a daemon."""

from collections import Counter
from itertools import product
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'daemon'))
try:
    import c23_structures_peers as runner
finally:
    sys.path.pop(0)


PEERS = ('gcc', 'clang')
PROFILES = ('spec', 'gcc', 'clang')
CALLBACKS = ('callback-storage', 'linked-callbacks', 'callback-parameter-bounds', 'wide-record-callbacks')
RECORDS = ('value_bit_fields', 'array_transport', 'pointer_transport', 'nested_transport',
           'union_transport', 'union_bit_fields', 'record_factory_callback', 'bool_bit_fields',
           'record_call_init', 'record_call_assign', 'record_call_arg', 'record_call_return')
LEGACY = ('list', 'tree', 'hash', 'ring', 'evaluator', 'machine', 'sort', 'mixed')


class NativePeerCases(unittest.TestCase):
    def check_suite(self, names, variants, controls, total, per_profile, **options):
        self.assertCountEqual(runner.PEERS, PEERS)
        self.assertCountEqual(runner.PROFILES, PROFILES)
        for peer in PEERS:
            with self.subTest(peer=peer):
                expected = [('peer', name, False, peer, peer, '', 'peer') for name in names]
                if options.get('stack'):
                    expected.extend(('peer', name, False, peer, other, '', 'peer')
                                    for name in names for other in PEERS if other != peer)
                if ('mixed', True) in variants:
                    expected.append(('wide', 'mixed', True, peer, peer, '', 'peer'))
                standalone = list(runner.cases(peer, True, **options))
                self.assertCountEqual(standalone, expected)
                rows = list(runner.cases(peer, False, **options))
                self.assertEqual(len(rows), len(set(rows)))
                self.assertCountEqual([row for row in rows if row[0] != 'abi'], expected)
                # Each peer's cases run once at -O0 and once at -O2.
                self.assertEqual(4 * len(standalone), controls)
                self.assertEqual(4 * len(rows), total)
                abi = [row for row in rows if row[0] == 'abi']
                self.assertEqual(Counter(row[5] for row in abi), dict.fromkeys(PROFILES, per_profile))
                directions = ((peer, 'ycxx'), ('ycxx', peer))
                pairs = [('abi', name, wide, provider, consumer, profile)
                         for (name, wide), (provider, consumer), profile in product(variants, directions, PROFILES)]
                self.assertCountEqual(abi, [(*key, mode) for key in pairs for mode in ('cold', 'resident')])
                # The resident result must immediately follow its matching cold reference.
                for key in pairs:
                    index = rows.index((*key, 'cold'))
                    self.assertLess(index + 1, len(rows))
                    self.assertEqual(rows[index + 1], (*key, 'resident'))

    def test_callbacks(self):
        self.check_suite(CALLBACKS, [(name, False) for name in CALLBACKS], 16, 208, 16, callbacks=True)

    def test_records(self):
        self.check_suite(RECORDS, [(name, False) for name in RECORDS], 48, 624, 48, records=True)

    def test_short_enums(self):
        name = 'short_enum_exchange'
        self.check_suite([name], [(name, False)], 4, 52, 4, short_enums=True)

    def test_stack(self):
        names = ('after8-c', 'after8-cpp', 'after9-c', 'after9-cpp')
        self.check_suite(names, [(name, False) for name in names], 32, 224, 16, stack=True)

    def test_legacy(self):
        self.check_suite(LEGACY, [('mixed', False), ('mixed', True)], 36, 132, 8)


if __name__ == '__main__':
    unittest.main()
