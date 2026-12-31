"""Synthetic input-integrity controls for the C23 freestanding sweep (#4308)."""

import hashlib
from pathlib import Path
import tempfile
import unittest

from tests.daemon import c23_freestanding as sweep


RUN = 'own/c23/fixture/x.run.c'
HEADER = 'own/c23/fixture/lookup.h'
LEAF = 'own/c23/fixture/parts/value.h'
WG14 = 'wg14/c23/example/x.reject.c'
MAIN = 'own/c23/fixture/main.c'
PROVIDER = 'own/c23/fixture/provider.c'
API = 'own/c23/fixture/api.h'


class FreestandingInputs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.root = self.base / 'tests'
        self.dest = self.base / 'stage'
        self.inputs = {
            RUN: b'#include "lookup.h"\nint main(void) { return VALUE; }\n',
            HEADER: b'#include "parts/value.h"\n',
            LEAF: b'#define VALUE 0\r\n',
            'own/c23/fixture/x.accept.c': b'int f(void);\n',
            WG14: b'#include "lookup.h"\n#error example\n',
            'wg14/c23/example/lookup.h': b'#define OTHER 1\n',
        }
        for name, data in self.inputs.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        self.expected = {name: hashlib.sha256(data).hexdigest() for name, data in self.inputs.items()}

    def assert_invalid(self, name, operation, *args):
        with self.assertRaises(ValueError) as caught:
            operation(*args)
        self.assertIn(name, str(caught.exception))

    def ordered_inputs(self):
        # N3096 §§5.1.1.1 and 5.1.2.1. Each source is a translation unit.
        # The wrapper and the shared declarations are only inputs to the sweep.
        ordered = {
            RUN: (b'// FLAGS: -pedantic-errors -fcompat=gcc\n'
                  b'// DRAFT-UNIT: main.c\n'
                  b'// DRAFT-UNIT: provider.c\n'
                  b'// DRAFT-UNIT: api.h @include\n'),
            MAIN: b'#include "api.h"\nint main(void) { return value(); }\n',
            PROVIDER: b'#include "api.h"\nconst char *example = "//! error";\nint value(void) { return VALUE; }\r\n',
            API: b'#include "lookup.h"\nint value(void);\n',
            WG14: b'#include "lookup.h"\n#error example //! error\n',
        }
        for name, data in ordered.items():
            (self.root / name).write_bytes(data)
            self.expected[name] = hashlib.sha256(data).hexdigest()
        return ordered

    def test_ordered_stages_measure_only_the_two_translation_units(self):
        self.ordered_inputs()
        inventory = sweep.manifest(self.root)
        self.assertEqual(inventory, self.expected)
        sweep.stage_inputs(self.root, self.dest, inventory)
        sweep.verify_inputs(self.dest, inventory)
        self.assertEqual({p.relative_to(self.dest).as_posix() for p in self.dest.rglob('*') if p.is_file()},
                         set(inventory))
        runs = [case for case in sweep.fixtures(self.dest, inventory) if case[1] == 'run']
        self.assertEqual(runs, [(name, 'run', ['-pedantic-errors', '-nostdinc'], set(), 'gcc')
                                for name in (MAIN, PROVIDER)])

    def test_ordered_manifest_requires_existing_sibling_sources_and_textual_headers(self):
        ordered = self.ordered_inputs()
        (self.root / 'own/c23/outside.c').write_bytes(ordered[MAIN])
        for extra in ('DRAFT-PART', 'DRAFT-DIAGNOSTICS', 'PEER', 'PP-MODULES', 'PP-EXPECT'):
            with self.subTest(directive=extra):
                (self.root / RUN).write_bytes(ordered[RUN] + f'// {extra}: other.c\n'.encode())
                with self.assertRaises(ValueError):
                    sweep.manifest(self.root)
        for bad in ('../outside.c', str(self.root / PROVIDER), './provider.c', 'x.run.c', 'main.c',
                    'missing.c', 'missing.h @include', 'api.h', 'api.h @header', 'provider.c @include'):
            with self.subTest(unit=bad):
                (self.root / RUN).write_bytes(ordered[RUN].replace(b'provider.c', bad.encode()))
                with self.assertRaises(ValueError):
                    sweep.manifest(self.root)

    def test_ordered_header_is_an_input_even_without_a_literal_include(self):
        ordered = self.ordered_inputs()
        for name in (MAIN, PROVIDER):
            data = ordered[name].replace(b'#include "api.h"', b'#include "lookup.h"\nint value(void);')
            (self.root / name).write_bytes(data)
            self.expected[name] = hashlib.sha256(data).hexdigest()
        self.assertEqual(sweep.manifest(self.root), self.expected)
        (self.root / RUN).write_bytes(b'// DRAFT-UNIT: api.h @include\n')
        with self.assertRaises(ValueError):
            sweep.manifest(self.root)

    def test_ordered_companion_change_after_discovery_prevents_staging(self):
        ordered = self.ordered_inputs()
        inventory = sweep.manifest(self.root)
        for name in (MAIN, PROVIDER, API):
            with self.subTest(name=name):
                path = self.root / name
                path.write_bytes(ordered[name].replace(b'value', b'other'))
                self.assert_invalid(name, sweep.stage_inputs, self.root, self.dest, inventory)
                path.write_bytes(ordered[name])
        sweep.stage_inputs(self.root, self.dest, inventory)
        sweep.verify_inputs(self.dest, inventory)

    def test_manifest_and_stage_include_only_sources_and_their_companions(self):
        for name in ('ignored.pp.c', 'ignored.run.cpp', 'unused.h'):
            (self.root / RUN).with_name(name).write_bytes(b'#include "absent.h"\n')
        inventory = sweep.manifest(self.root)
        self.assertEqual(inventory, self.expected)
        sweep.stage_inputs(self.root, self.dest, inventory)
        sweep.verify_inputs(self.dest, inventory)
        self.assertEqual({p.relative_to(self.dest).as_posix(): p.read_bytes()
                          for p in self.dest.rglob('*') if p.is_file()}, self.inputs)

    def test_missing_transitive_include_prevents_discovery_and_copy(self):
        leaf = self.root / LEAF
        leaf.unlink()
        self.assert_invalid(LEAF, sweep.manifest, self.root)
        self.assert_invalid(LEAF, sweep.stage_inputs, self.root, self.dest, self.expected)
        leaf.write_bytes(self.inputs[LEAF])
        self.assertEqual(sweep.manifest(self.root), self.expected)

    def test_source_changed_after_discovery_fails_staging(self):
        inventory = sweep.manifest(self.root)
        (self.root / LEAF).write_bytes(b'#define VALUE 1\r\n')
        self.assert_invalid(LEAF, sweep.stage_inputs, self.root, self.dest, inventory)
        self.assertEqual(inventory, self.expected)

    def test_preflight_detects_omission_and_same_size_edit_then_accepts_restoration(self):
        sweep.stage_inputs(self.root, self.dest, self.expected)
        for name in (HEADER, LEAF, RUN, WG14):
            with self.subTest(name=name):
                path = self.dest / name
                path.unlink()
                self.assert_invalid(name, sweep.verify_inputs, self.dest, self.expected)
                path.write_bytes(b'!' + self.inputs[name][1:])
                self.assert_invalid(name, sweep.verify_inputs, self.dest, self.expected)
                path.write_bytes(self.inputs[name])
                sweep.verify_inputs(self.dest, self.expected)

    def test_quoted_include_cannot_escape_the_input_tree(self):
        (self.base / 'outside.h').write_bytes(self.inputs[LEAF])
        (self.root / HEADER).write_bytes(b'#include "../../../../outside.h"\n')
        self.assert_invalid('outside.h', sweep.manifest, self.root)

    def test_untrusted_manifest_paths_are_checked_before_copy_or_verification(self):
        outside = self.base / 'outside.h'
        outside.write_bytes(self.inputs[LEAF])
        self.dest.mkdir()
        for name in ('../outside.h', str(outside)):
            with self.subTest(name=name):
                inventory = {name: self.expected[LEAF]}
                self.assert_invalid('outside.h', sweep.stage_inputs, self.root, self.dest, inventory)
                self.assert_invalid('outside.h', sweep.verify_inputs, self.dest, inventory)
                self.assertEqual(outside.read_bytes(), self.inputs[LEAF])

    def test_matching_bytes_do_not_authorize_a_symlinked_companion(self):
        leaf = self.root / LEAF
        other = self.base / 'copy.h'
        other.write_bytes(leaf.read_bytes())
        leaf.unlink()
        leaf.symlink_to(other)
        self.assert_invalid(LEAF, sweep.manifest, self.root)
        self.assert_invalid(LEAF, sweep.stage_inputs, self.root, self.dest, self.expected)

    def test_staged_parent_symlink_cannot_redirect_copy_or_verification(self):
        other = self.base / 'other'
        other.mkdir()
        leaf = self.dest / LEAF
        leaf.parent.parent.mkdir(parents=True)
        leaf.parent.symlink_to(other, target_is_directory=True)
        self.assert_invalid('parts', sweep.stage_inputs, self.root, self.dest, self.expected)
        self.assertFalse((other / leaf.name).exists())
        (other / leaf.name).write_bytes(self.inputs[LEAF])
        self.assert_invalid('parts', sweep.verify_inputs, self.dest, {LEAF: self.expected[LEAF]})
