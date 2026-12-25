"""Check resource-directory ordering and isolation in cold and resident -E (#473)."""

from pathlib import Path
import re
import sys

from process import Env, failures


FIXTURE = Path(__file__).parent / 'embed-dir'
RESOURCES = {
    'src/inputs/shared.bin': b'd',
    'cwd/inputs/shared.bin': b'e',
    'cwd/inputs/remote.bin': b'h',
    'second-cwd/inputs/remote.bin': b'l',
    'first/inputs/shared.bin': b'f',
    'first/inputs/remote.bin': b'i',
    'first/inputs/mutable.bin': b'k',
    'second/inputs/shared.bin': b'g',
    'second/inputs/remote.bin': b'j',
    'include/inputs/header-only.bin': b'm',
}
ARRAY_VALUE = re.compile(rb'unsigned char (\w+)\[\]\s*=\s*\{\s*(\d+)\s*\};')
LEGACY = b'''#include <measure.h>
#if __has_embed(<inputs/header-only.bin>) != __STDC_EMBED_FOUND__
#error no-option lookup should use the include directory
#endif
int header_witness = INCLUDE_MARK;
unsigned char header_resource[] = {
#embed <inputs/header-only.bin>
};
'''
SEMANTIC = b'''#if __has_embed(<inputs/shared.bin>) == __STDC_EMBED_FOUND__
int resource_status(void) { return 29; }
#else
#error explicit resource missing during C analysis
#endif
'''


def check_embed_directories(world):
    root = world.scope
    for name, data in RESOURCES.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    (root / 'include/measure.h').write_text('#define INCLUDE_MARK 31\n')
    (root / 'first/resource-only.h').write_text('#define RESOURCE_DIRECTORY_HEADER 32\n')
    for name in ('resource-order.c', 'resource-is-not-a-header.c'):
        (root / 'src' / name).write_bytes((FIXTURE / name).read_bytes())
    (root / 'src/legacy.c').write_bytes(LEGACY)
    (root / 'src/semantic.c').write_bytes(SEMANTIC)
    cwd = root / 'cwd'
    other = root / 'second-cwd'

    def compare(args, directory=cwd):
        cold = world.cxx(args, directory, world.cold)
        resident = world.cxx(args, directory, world.daemon)
        assert cold == resident, (args, directory, cold, resident)
        return cold

    def check_values(options, path, expected, directory=cwd):
        result = compare([*options, '-E', path], directory)
        status, output, diagnostics = result
        assert status == 0 and not diagnostics, (options, directory, result)
        marker = rb'^# [0-9]+ "[^"\n]*' + re.escape(Path(path).name.encode()) + b'"'
        assert re.search(marker, output, re.M), output
        assert re.search(rb'int header_witness\s*=\s*31\s*;', output), output
        values = {name.decode(): int(value) for name, value in ARRAY_VALUE.findall(output)}
        assert values == expected, (options, directory, values, expected)
        return result

    def rejects(options, path, message):
        status, _, diagnostics = compare([*options, '-E', path])
        assert status == 1 and message in diagnostics, (options, status, diagnostics)

    def resource_values(angled, quoted, mutable=107):
        return dict(quoted_local=100, angled_explicit=angled, quoted_no_local=quoted, mutable_resource=mutable)

    order = '../src/resource-order.c'
    legacy_path = '../src/legacy.c'
    ordinary = ('--embed-dir=../first', '--embed-dir=../second')
    mutable = root / 'first/inputs/mutable.bin'
    daemon_pid = None
    for language, standard in (('c', 'c23'), ('c++', 'c++26')):
        for profile in ('spec', 'gcc', 'clang'):
            common = ['-x', language, f'-std={standard}', '-ffreestanding', '-nostdinc', '-I../include']
            args = [*common, f'-fcompat={profile}']
            legacy = check_values(args, legacy_path, {'header_resource': 109})
            if daemon_pid is None:
                daemon_pid = world.pid()
            quoted_first, quoted_second = (104, 104) if profile == 'clang' else (105, 106)
            first = check_values([*args, *ordinary], order, resource_values(102, quoted_first))
            check_values([*args, *reversed(ordinary)], order, resource_values(103, quoted_second))
            check_values([*args, *ordinary], order, resource_values(102, 108 if profile == 'clang' else 105), other)
            assert check_values([*args, *ordinary], order, resource_values(102, quoted_first)) == first
            rejects([*args, *ordinary], '../src/resource-is-not-a-header.c',
                    b'../src/resource-is-not-a-header.c:1:10: error: no readable header was found in the include search path: <resource-only.h>')
            rejects([*args, '--embed-dir', '../first'], order, b"use '--embed-dir=DIR' to add a resource directory")
            if profile == 'clang':
                check_values([*common, '--embed-dir=', '-fcompat=clang', *ordinary], order, resource_values(101, 104))
            else:
                rejects([*args, '--embed-dir=', *ordinary], order, b"'--embed-dir=' requires a directory")

            mutable.write_bytes(b'')
            check_values([*args, *ordinary], order, resource_values(102, quoted_first, 88))
            mutable.unlink()
            check_values([*args, *ordinary], order, resource_values(102, quoted_first, 77))
            mutable.write_bytes(RESOURCES['first/inputs/mutable.bin'])
            assert check_values([*args, *ordinary], order, resource_values(102, quoted_first)) == first
            assert check_values(args, legacy_path, {'header_resource': 109}) == legacy
            if language == 'c':
                syntax = [*args, *ordinary, '-fsyntax-only']
                assert compare([*syntax, '../src/semantic.c']) == (0, b'', b''), profile
                assert compare([*syntax, order]) == (0, b'', b''), profile
                # N3096 §6.7.10. The resource supplies one byte, so the next
                # written element exceeds the edited destination bound.
                source = root / 'src/resource-order.c'
                original = source.read_bytes()
                edited = original.replace(b'quoted_local[]', b'quoted_local[1]').replace(
                    b'#embed "inputs/shared.bin"\n', b'#embed "inputs/shared.bin"\n, 99\n')
                source.write_bytes(edited)
                status, output, diagnostics = compare([*syntax, order])
                expected = b'../src/resource-order.c:19:3: error: excess elements in C array initializer'
                assert status == 1 and not output and expected in diagnostics, (profile, status, output, diagnostics)
                source.write_bytes(original)
                assert compare([*syntax, order]) == (0, b'', b''), profile
            world.same_daemon(f'embed directories in {standard}/{profile}', daemon_pid)


if __name__ == '__main__':
    env = Env(str(Path(sys.argv[1]).resolve()))
    try:
        check_embed_directories(env)
    finally:
        env.close()
    sys.exit(bool(failures))
