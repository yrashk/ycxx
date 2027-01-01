"""C23 file-scope record definitions, declarators and linkage across edits (#4954–4960)."""

import os
import platform
from struct import pack
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


HEADER = """extern struct Entry entry;
extern union Slot selected;
extern struct End *slot;
struct Tail *last;
#define FIELDS int x; int y;
"""
PROGRAM = """#include "objects.h"
struct Pair { FIELDS } item = {.y = 13};
union Code { int x; int y; } code = {.y = 23};
struct { int x; int y; } point = {29, 31};
union { int x; int y; } number = {.y = 37};

static struct Private { FIELDS } hidden = {.y = 41};
struct Private visible = {.y = 43};
extern struct Later { FIELDS } later;
struct Later later = {.y = 47};
struct Empty { FIELDS } blank;
extern struct Empty blank;

struct Group { int x; int y; } first = {1, 2}, second = {.y = 3};
struct Row { FIELDS } rows[2] = {{11, 13}, {17, 19}};

struct Entry { FIELDS };
struct Entry entry = {.y = 53};
union Slot { int x; int y; };
union Slot selected;
union Slot selected = {.y = 59};
typedef union Choice { int x; int y; } Choice;
extern Choice pending;
Choice pending;

struct Node { FIELDS } *link;
extern struct Node *link;

struct End { FIELDS };
struct End *slot;
struct Tail { FIELDS };
extern struct Tail *last;

int main(void)
{
    if (hidden.y != 41 || visible.y != 43) return 1;
    if (blank.y != 0 || pending.x != 0) return 2;
    if (link != 0) return 3;
    if (code.y != 23 || point.x != 29 || number.y != 37) return 4;
    if (first.y != 2 || second.y != 3 || later.y != 47) return 5;
    if (entry.y != 53) return 6;
    if (slot != 0) return 7;
    if (last != 0) return 8;
    return item.y + rows[1].y + selected.y;
}
"""


def inspect(binary, target, wide, value):
    objects = parse_storage(binary, target)
    zeros = (0, 0) if wide else (0,)

    def ints(name, *values):
        data = pack('<' + 'i' * len(values), *values)
        check_storage(objects, target, name, 4, len(data), int.from_bytes(data, 'little'))

    for name, y in (('item', value), ('visible', 43), ('later', 47), ('blank', 0), ('entry', 53)):
        ints(name, *zeros, y)
    for name, member in (('code', 23), ('number', 37), ('selected', 59), ('pending', 0)):
        ints(name, member)
    ints('point', 29, 31)
    ints('first', 1, 2)
    ints('second', 0, 3)
    # Inserting a middle field redirects both positional second values.
    pad = (0,) if wide else ()
    ints('rows', 11, 13, *pad, 17, 19, *pad)
    for pointer in ('link', 'slot', 'last'):
        check_storage(objects, target, pointer, 8, 8, 0)
    # Only hidden has internal linkage. Subsequent uses of its tag do not inherit static.
    [hidden] = [s for s in objects.values() if not s.external]
    expected = pack('<3i', 0, 0, 41) if wide else pack('<2i', 0, 41)
    assert hidden.alignment >= 4 and hidden.offset % 4 == 0, hidden
    assert hidden.contents and hidden.contents[:len(expected)] == expected, hidden
    # PARITY: by design: Mach-O gives the available section extent.
    if target == 'arm64-apple-darwin':
        assert hidden.size >= len(expected), hidden
    else:
        assert hidden.size == len(expected), hidden


def check_objects(world):
    source = world.scope / 'objects.c'
    header = world.scope / 'objects.h'
    wide = HEADER.replace('int y;', 'int middle; int y;')
    edited = PROGRAM.replace('item = {.y = 13}', 'item = {.y = 61}')
    assert wide != HEADER and edited != PROGRAM
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, wider, value):
                (rc, diagnostics, binary), _ = compile_pair(world, source, text, options)
                assert rc == 0 and not diagnostics and binary, (options, diagnostics)
                inspect(binary, target, wider, value)
                # PARITY: by design: run the linked ELF on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, value + (0 if wider else 19) + 59)
                return binary

            header.write_text(HEADER)
            original = valid(PROGRAM, False, 13)
            if pid is None:
                pid = world.pid()
            changed = valid(edited, False, 61)
            header.write_text(wide)
            larger = valid(edited, True, 61)
            assert len({original, changed, larger}) == 3, options
            invalid = edited.replace('item = {.y', 'item = {.missing')
            for text in (invalid, '\n' + invalid.replace('.missing', '   .missing')):
                check_error(world, source, text, options, '.missing', 'missing')
            outside = edited.replace('{17, 19}', '[2].y = 19')
            check_error(world, source, outside, options, '[2].y', '2')
            duplicate = edited + 'union Slot selected = {7};\n'
            check_error(world, source, duplicate, options, 'selected = {7}', 'selected')
            conflict = edited.replace('extern struct Node *link;', 'extern struct Entry *link;')
            check_error(world, source, conflict, options, 'Entry *link', 'link')
            # Both the extern and the tentative pointer introduce a tag.
            # The later definition must agree with its kind before any redeclaration.
            for tag in ('End', 'Tail'):
                definition = f'struct {tag} {{'
                wrong = f'union {tag} {{'
                check_error(world, source, edited.replace(definition, wrong), options, wrong, tag)
                assert valid(edited, True, 61) == larger, (options, tag)
            header.write_text(wide.replace('extern struct Entry', 'extern union Entry'))
            check_error(world, source, edited, options, 'struct Entry {', 'Entry')
            header.write_text(wide)
            assert valid(edited, True, 61) == larger, options
            header.write_text(HEADER)
            assert valid(edited, False, 61) == changed, options
            assert valid(PROGRAM, False, 13) == original, options
            world.same_daemon(f'C23 record objects in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 record checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_objects(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
