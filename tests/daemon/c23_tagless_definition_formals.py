"""C23 definition formals and pointer results from tagless structs (#3917/#3919)."""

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


RESULT_HEADER = (
    'typedef struct { int stamp; } Serial;\n'
    'typedef struct { int stamp; } SeparateSerial;\n'
    'typedef Serial Mirror;\n'
    'typedef Mirror ResultName;\n'
    'typedef const Serial *Borrowed;\n'
)
RESULT_SOURCE = (
    '#include "result.h"\n'
    'Borrowed take_right(Borrowed first, Borrowed second);\n'
    'const ResultName *take_right(Borrowed first, Borrowed const second) {\n'
    '  return second;\n'
    '}\n'
)


def check_result_edits(world, source, header):
    daemon = None
    for profile in C_PROFILES:
        for target in TARGETS:
            options = ['-std=c23', f'-fcompat={profile}', f'--target={target}']
            header.write_text(RESULT_HEADER)
            (status, diagnostics, original), (cold, _) = compile_pair(world, source, RESULT_SOURCE, options)
            assert status == 0 and not diagnostics and original, (status, diagnostics, options)
            functions = [row for row in cold if row.get('kind') == 'FunctionIr' and row.get('key') == 'take_right']
            assert functions and all(row['span']['file'].endswith(source.name) and
                                     row['span']['line'] == 3 for row in functions), functions
            if daemon is None:
                daemon = world.pid()

            header.write_text(RESULT_HEADER.replace('Mirror ResultName', 'Serial ResultName'))
            (status, diagnostics, equivalent), _ = compile_pair(world, source, RESULT_SOURCE, options)
            assert status == 0 and not diagnostics and equivalent == original, (status, diagnostics, options)

            header.write_text(RESULT_HEADER.replace('Mirror ResultName', 'SeparateSerial ResultName'))
            (status, diagnostics, binary), _ = compile_pair(world, source, RESULT_SOURCE, options)
            assert status == 1 and binary is None, (status, diagnostics)
            lines = RESULT_SOURCE.splitlines()
            definition_col = lines[2].index('take_right') + 1
            declaration_col = lines[1].index('take_right') + 1
            assert f'{source.name}:3:{definition_col}: error: incompatible declarations of C function' in diagnostics
            assert f'{source.name}:2:{declaration_col}: note: ' in diagnostics

            header.write_text(RESULT_HEADER)
            (status, diagnostics, repaired), _ = compile_pair(world, source, RESULT_SOURCE, options)
            assert status == 0 and not diagnostics and repaired == original, (status, diagnostics, options)
            world.same_daemon(f'C23 tagless pointer result repairs in {profile}/{target}', daemon)


def check_navigation(world, source, header, text, declarations, uses):
    (source.parent / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(source.parent), 'file': str(source),
        'arguments': ['ycxx', '-std=c23', '-fcompat=spec', '-ffreestanding', '-c', str(source)],
    }]))
    editor = Editor(world, source.parent)
    try:
        editor.open(source, text, language_id='c')
        assert editor.diagnostics(source, 1, 'definition accepted in editor') == []
        for use, row, name in uses:
            col = text.splitlines()[use].index(name)
            location = editor.definition(source, use, col, f'definition for {name}')
            assert location == (header.as_uri(), row, declarations.splitlines()[row].index(name)), location
    finally:
        assert editor.finish() == 0


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        root = world.scope.resolve()
        source, header = root / 'inspect.c', root / 'panel.h'
        check_edits(world, source, header)
        check_navigation(world, source, header, SOURCE, HEADER, [(2, 2, 'EntryPanel'), (2, 3, 'ExitPanel')])
        source, header = root / 'return.c', root / 'result.h'
        check_result_edits(world, source, header)
        check_navigation(world, source, header, RESULT_SOURCE, RESULT_HEADER,
                         [(1, 4, 'Borrowed'), (2, 3, 'ResultName')])
    finally:
        world.close()
    sys.exit(bool(failures))
