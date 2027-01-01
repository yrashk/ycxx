"""C23 block record completion, enclosing tags and local bound edits (#4893)."""

import json
import os
import platform
import sys

from c23_native_activation import driver_image, execute
from lsp import Editor, expect
from c23_static_arrays import compile_pair, C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_definitions(world):
    directory = FIXTURES / 'block-record-definitions'
    source = world.scope / 'definitions.c'
    header = world.scope / 'outer.h'
    original = (directory / 'outer.h').read_text()
    hidden = original.replace('N = 7', 'N = 9')
    larger = original.replace('int b;', 'int b; int c;')
    provider = (directory / 'definitions.h').read_text()
    edited = provider.replace('N = 3', 'N = 5')
    functions = ('recursive_size', 'pair_value', 'union_value', 'restored', 'local_size')
    conflict = (directory / 'redefinition.reject.c').read_text()
    repaired = conflict.replace('struct Local { int key; };', 'struct Local;')
    incomplete = (directory / 'recursive.reject.c').read_text()
    bound = (directory / 'bound.reject.c').read_text()
    assert len({original, hidden, larger}) == 3 and provider != edited and conflict != repaired
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=functions):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # The file enumerator never determines the bound of the local structure member.
            header.write_text(hidden)
            assert valid(provider) == before, options
            for layout, text, changed in ((hidden, edited, 'local_size'), (larger, provider, 'restored')):
                header.write_text(layout)
                binary, ir = valid(text)
                assert binary != before[0], (options, changed)
                for name in functions:
                    if name != changed:
                        assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            legal = valid(repaired, ('conflict',))
            check_error(world, source, conflict, options, 'Local { unsigned', 'Local', syntax_only=True)
            assert valid(repaired, ('conflict',)) == legal, options
            check_error(world, source, incomplete, options, 'struct Node child', 'struct', syntax_only=True)
            check_error(world, source, bound, options, 'slots[N]', 'N', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block record definitions in {profile}/{target}', pid)


def navigation(world):
    path = world.scope / 'node.c'
    initial = """struct Node;
int bytes(void) {
    struct Node;
    struct Node {
        struct Node *next;
    };
    return sizeof(struct Node);
}
"""
    # Keep the pointer's use site fixed while changing the target, then
    # move both ranges. The old use site becomes whitespace.
    removed = initial.replace('    struct Node;\n', '\n')
    moved = removed.replace('    struct Node {', '      struct Node {').replace(
        '        struct Node *next;', '                              \n          struct Node *next;')
    path.write_text(initial)
    (world.scope / 'compile_commands.json').write_text(json.dumps([
        dict(directory=str(world.scope), file=path.name, arguments=['cc', '-std=c23', '-c', path.name])]))
    editor = Editor(world, world.scope)
    try:
        assert editor.capabilities.get('definitionProvider')
        for version, (text, target) in enumerate(((initial, (2, 11)), (removed, (3, 11)),
                                                   (moved, (3, 13)), (initial, (2, 11))), 1):
            what = f'node.c version {version}'
            if version == 1:
                editor.open(path, text, language_id='c')
                pid = world.pid()
            else:
                editor.change(path, text, version)
            expect(editor.diagnostics(path, version, what), [], what)
            lines = text.splitlines()
            assert lines[target[0]][target[1]:].startswith('Node')
            row, = [i for i, line in enumerate(lines) if '*next' in line]
            column = lines[row].index('Node') + 1
            actual = editor.definition(path, row, column, what)
            expect(actual, (path.as_uri(), *target), what)
            if text == moved:
                expect(editor.definition(path, 4, 16, what), None, 'old use in whitespace')
            world.same_daemon(what, pid)
    finally:
        expect(editor.finish(), 0, 'LSP shutdown')


def layout(world, kind):
    source = world.scope / (kind + '.c')
    member = {'volatile': 'volatile int value;', 'flexible': 'int count; int data[];'}[kind]
    original = 'int main(void) {\n    struct Local { ' + member + ' };\n    return sizeof(struct Local);\n}\n'
    wider = original.replace('Local { ', 'Local { int prefix; ')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, size):
                (status, diagnostics, obj), _ = compile_pair(world, source, text, options)
                assert status == 0 and not diagnostics and obj, (options, text, status, diagnostics)
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / kind
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, size)
                return obj

            first = valid(original, 4)
            if pid is None:
                pid = world.pid()
            assert valid(wider, 8) != first, options
            assert valid(original, 4) == first, options
            world.same_daemon(kind, pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_definitions(world)
        layout(world, 'volatile')
        layout(world, 'flexible')
        navigation(world)
    finally:
        world.close()
    sys.exit(bool(failures))
