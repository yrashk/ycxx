"""Recursive C23 block member compatibility survives layout, link and qualifier edits (#4902)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_recursive(world):
    directory = FIXTURES / 'block-recursive-compat'
    source = world.scope / 'recursive.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    provider = (directory / 'provider.h').read_text()
    order = 'struct Node *next; int key;', 'int key; struct Node *next;'
    swapped = original.replace(*order)
    matching = provider.replace(*order)
    assert original != swapped and provider != matching
    edits = []
    for name, old, new in (
        ('later', 'unsigned int key', 'int key'),
        ('mutual', 'unsigned int weight', 'int weight'),
        ('tag', 'struct Other', 'struct Right'),
        ('qualifier', 'const struct Node', 'struct Node'),
        ('volatile', 'volatile struct Node', 'struct Node'),
    ):
        bad = (directory / f'{name}.reject.c').read_text()
        repaired = bad.replace(old, new)
        assert bad != repaired
        edits.append((bad, repaired))

    # Both inputs are valid C. Exercise the implementation limit and
    # recovery without turning the larger graph into a conformance reject.
    def cycle(count):
        tags = ''.join(f'struct N{i};\n' for i in range(count))
        tags += ''.join(f'struct N{i} {{ struct N{(i + 1) % count} *next; int key; }};\n'
                        for i in range(count))
        return (tags + 'int through(struct N0 *source) {\n' + tags +
                '    struct N0 *local = source;\n    return local->key;\n}\n')

    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=('self_link', 'mutual_link')):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            header.write_text(swapped)
            binary, ir = valid(matching)
            assert binary != before[0] and ir['mutual_link'] == before[1]['mutual_link'], options
            header.write_text(original)
            # The error is at the assignment even when the mismatch follows a back edge.
            for bad, repaired in edits:
                legal = valid(repaired, ('bad',))
                check_error(world, source, bad, options, 'local = source;', 'source', syntax_only=True)
                assert valid(repaired, ('bad',)) == legal, options
            limit = valid(cycle(64), ('through',))
            check_error(world, source, cycle(65), options, 'local = source;', 'source',
                        'comparison of these distinct C record types is not supported', syntax_only=True)
            assert valid(cycle(64), ('through',)) == limit, options
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block recursive compatibility in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_recursive(world)
    finally:
        world.close()
    sys.exit(bool(failures))
