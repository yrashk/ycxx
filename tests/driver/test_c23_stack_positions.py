"""Independent #5033 controls for stack observation receipts, with synthetic offsets."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'daemon'))
try:
    from c23_stack_positions import positions
finally:
    sys.path.pop(0)


# These maps exercise the scan boundaries. Neither is a peer baseline.
FIELDS = ('first.a[0]', 'between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end')
LAST = FIELDS[2:]
PAIR = ('first.a[0]', 'second.a[0]', 'end')
LIMITS = {'8': 24, '9': 28, 'last9': 20, 'last7': 8, 'pair8': 12}
COMPACT = {
    '8': dict(zip(FIELDS, (0, 4, 8, 12, 16, 20))),
    '9': dict(zip((*FIELDS, 'p9'), (4, 8, 12, 16, 20, 24, 0))),
    'last9': dict(zip((*LAST, 'p9'), (4, 8, 12, 16, 0))),
    'last7': dict(zip(LAST, (0, 4, 8, 12))),
    'pair8': dict(zip(PAIR, (0, 4, 8))),
}
PADDED = {
    '8': dict(zip(FIELDS, (0, 8, 12, 16, 20, 24))),
    '9': dict(zip((*FIELDS, 'p9'), (8, 12, 16, 20, 24, 28, 0))),
    'last9': dict(zip((*LAST, 'p9'), (8, 12, 16, 20, 0))),
    'last7': dict(zip(LAST, (4, 8, 12, 16))),
    'pair8': dict(zip(PAIR, (0, 8, 12))),
}


def report(layout):
    lines = []
    for n, fields in layout.items():
        limit = LIMITS[n]
        lines.extend(f'{n} callee {name} SP+{offset}' for name, offset in fields.items())
        ordered = sorted(fields, key=fields.get)
        lines.extend(f'{n} caller exact {name} SP+{fields[name]}' for name in ordered if fields[name] < limit)
        lines.extend(f'{n} caller extended {name} SP+{fields[name]}' for name in ordered)
        lines.extend(f'{n} {name} no exact caller observation' for name in fields if fields[name] >= limit)
    return lines


class StackPositions(unittest.TestCase):
    def test_complete_reports(self):
        high = {n: {**fields, 'end': 52} for n, fields in PADDED.items()}
        for layout in (COMPACT, PADDED, high):
            with self.subTest(layout=layout):
                self.assertEqual(positions(report(layout)), layout)

    def test_each_observation_required_exactly_once(self):
        lines = report(PADDED)
        for i, line in enumerate(lines):
            with self.subTest(missing=line), self.assertRaises(ValueError):
                positions(lines[:i] + lines[i + 1:])
            with self.subTest(duplicate=line), self.assertRaises(ValueError):
                positions(lines[:i] + [line] + lines[i:])
        for layout in ({}, {'8': PADDED['8']}, {'9': PADDED['9']}, {n: PADDED[n] for n in ('8', '9')}):
            with self.subTest(layout=layout), self.assertRaises(ValueError):
                positions(report(layout))
        for n in LIMITS:
            with self.subTest(missing_signature=n), self.assertRaises(ValueError):
                positions(report({k: v for k, v in PADDED.items() if k != n}))

    def test_missing_field_across_all_sources(self):
        for n, field in (('8', 'end'), ('9', 'p9'), ('last9', 'p9'), ('last7', 'last.a[2]'),
                         ('pair8', 'second.a[0]')):
            layout = {**PADDED, n: {k: v for k, v in PADDED[n].items() if k != field}}
            with self.subTest(prefix=n, field=field), self.assertRaises(ValueError):
                positions(report(layout))

    def test_exact_coverage_depends_on_signature(self):
        for n, offset in LIMITS.items():
            field = 'last.a[1]' if n == 'last7' else 'end'
            missing = f'{n} {field} no exact caller observation'
            for layout, old, new in (
                    (PADDED, missing, f'{n} caller exact {field} SP+{offset}'),
                    (COMPACT, f'{n} caller exact {field} SP+{offset - 4}', missing)):
                lines = report(layout)
                lines[lines.index(old)] = new
                with self.subTest(old=old), self.assertRaises(ValueError):
                    positions(lines)

    def test_agreement_is_required_in_both_directions(self):
        for n, fields in PADDED.items():
            field = min(fields, key=fields.get)
            for source in ('callee', 'caller exact', 'caller extended'):
                lines = report(PADDED)
                key = f'{n} {source} {field} SP+'
                lines[lines.index(key + str(fields[field]))] = key + '52'
                with self.subTest(signature=n, source=source), self.assertRaises(ValueError):
                    positions(lines)

    def test_consistent_but_invalid_offsets(self):
        # Reject aliases, unaligned words and positions outside the extended scan.
        for n, fields in PADDED.items():
            for offset in (min(fields.values()), 26, 56, 64):
                layout = {**PADDED, n: {**fields, 'end': offset}}
                with self.subTest(signature=n, offset=offset), self.assertRaises(ValueError):
                    positions(report(layout))

    def test_failure_lines_cannot_be_ignored(self):
        for line in ('8 caller exact SP+4 ambiguous', '9 caller extended SP+52 ambiguous',
                     '9 callee p9 invalid tag', '8 between observations disagree or incomplete'):
            with self.subTest(line=line), self.assertRaises(ValueError):
                positions(report(PADDED) + [line])


if __name__ == '__main__':
    unittest.main()
