"""Static C23 images after promoted member, selection and layout edits (#4890)."""

import os
from struct import pack
import sys

from c23_scalar_alignment import check_storage, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_promoted(world):
    directory = FIXTURES / 'file-promoted-initializers'
    source = world.scope / 'promoted.c'
    header = world.scope / 'records.h'
    original = (directory / 'records.h').read_text()
    larger = original.replace('int high;', 'int high; int extra;')
    provider = (directory / 'provider.h').read_text()
    switched = provider.replace('.alias = 41', '.value = 89')
    assert original != larger and provider != switched
    excess = (directory / 'excess.reject.c').read_text()
    nonconstant = (directory / 'nonconstant.reject.c').read_text()
    unknown = (directory / 'unknown.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def check(objects, name, *fields):
                data = pack('<' + 'i' * len(fields), *fields)
                check_storage(objects, target, name, 4, len(data), int.from_bytes(data, 'little'))

            def inspect(layout, text):
                header.write_text(layout)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                extra = (0,) if layout == larger else ()
                # Adding extra takes the positional 11, while the designated tail stays last.
                check(objects, 'onward', 0, 5, 7, 11, *extra)
                check(objects, 'revised', 13, 19, 23, *extra, 29)
                check(objects, 'sparse', 0, 0, 31, *extra, 0)
                check(objects, 'alternate', 0, 89 if text == switched else 41, 43)
                check(objects, 'restored', 47, 59, 0)
                return binary

            before = inspect(original, provider)
            if pid is None:
                pid = world.pid()
            assert inspect(original, switched) != before, options
            assert inspect(larger, provider) != before, options
            for text, fields in ((unknown, (0, 0, 0, 67, 0)), (excess, (0, 0, 71, 73, 79))):
                source.write_text(text)
                _, objects = require_placement(world, source, target, profile)
                check(objects, 'bad', *fields)
            header.write_text(original)
            check_error(world, source, unknown, options, '.extra', 'extra')
            check_error(world, source, excess, options, '73, 79', '79')
            check_error(world, source, nonconstant, options, '.alias = source', 'source')
            assert inspect(original, provider) == before, options
            world.same_daemon(f'C23 file promoted initializers in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_promoted(world)
    finally:
        world.close()
    sys.exit(bool(failures))
