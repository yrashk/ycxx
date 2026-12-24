"""C23 definition formals from a complete tagless struct (#3917)."""

import json
import os
import sys

from lsp import Editor
from c23_static_arrays import C_PROFILES, TARGETS, compile_pair
from process import Env, failures


HEADER = (
    'typedef struct { int position; } ReferencePanel;\n'
    'typedef struct { int position; } AlternatePanel;\n'
    'typedef ReferencePanel EntryPanel;\n'
    'typedef ReferencePanel ExitPanel;\n'
)
SOURCE = (
    '#include "panel.h"\n'
    'int inspect_panels(const ReferencePanel *first, const ExitPanel *second);\n'
    'int inspect_panels(const EntryPanel *const first, const ExitPanel *second) {\n'
    '  return first == nullptr || second == 0;\n'
    '}\n'
)


def object_ok(world, source, options):
    (status, diagnostics, binary), (cold, resident) = compile_pair(world, source, SOURCE, options)
    assert status == 0 and not diagnostics and binary, (status, diagnostics, options)
    for label, trace in (('cold', cold), ('resident', resident)):
        functions = [row for row in trace if row.get('kind') == 'FunctionIr' and
                     row.get('key') == 'inspect_panels']
        if label == 'resident' and not functions:
            [build] = [row for row in trace if row.get('kind') == 'Build']
            assert build['outcome'] == 'reused', trace
            continue
        assert functions and all(row['span']['file'].endswith(source.name) and
                                 row['span']['line'] == 3 for row in functions), functions
    return binary


def conflict(world, source, options, text=SOURCE):
    (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
    assert status == 1 and binary is None, (status, diagnostics)
    lines = diagnostics.splitlines()
    assert any(line.startswith(f'{source.name}:3:5: error: incompatible declarations of C function')
               for line in lines), diagnostics
    assert any(line.startswith(f'{source.name}:2:5: note: ') for line in lines), diagnostics


def check_edits(world, source, header):
    original_daemon = None
    for profile in C_PROFILES:
        for target in TARGETS:
            options = ['-std=c23', f'-fcompat={profile}', f'--target={target}']
            header.write_text(HEADER)
            initial = object_ok(world, source, options)
            if original_daemon is None:
                original_daemon = world.pid()

            # Rebinding only the included typedef selects a distinct, equal-layout record.
            header.write_text(HEADER.replace('ReferencePanel EntryPanel', 'AlternatePanel EntryPanel'))
            conflict(world, source, options)

            # A change to pointee qualification is incompatible even though outer const is adjusted.
            header.write_text(HEADER)
            conflict(world, source, options, SOURCE.replace('const EntryPanel *const', 'EntryPanel *const'))

            assert object_ok(world, source, options) == initial, options
            world.same_daemon(f'C23 tagless formal repairs in {profile}/{target}', original_daemon)


def check_navigation(world, source, header):
    (source.parent / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(source.parent), 'file': str(source),
        'arguments': ['ycxx', '-std=c23', '-fcompat=spec', '-ffreestanding', '-c', str(source)],
    }]))
    editor = Editor(world, source.parent)
    try:
        editor.open(source, SOURCE, language_id='c')
        assert editor.diagnostics(source, 1, 'definition accepted in editor') == []
        line = SOURCE.splitlines()[2]
        for row, name in ((2, 'EntryPanel'), (3, 'ExitPanel')):
            location = editor.definition(source, 2, line.index(name), f'definition for {name}')
            assert location == (header.as_uri(), row, HEADER.splitlines()[row].index(name)), location
    finally:
        assert editor.finish() == 0


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        root = world.scope.resolve()
        source, header = root / 'inspect.c', root / 'panel.h'
        check_edits(world, source, header)
        check_navigation(world, source, header)
    finally:
        world.close()
    sys.exit(bool(failures))
