"""Check the language boundary of __has_cpp_attribute through ordinary -E (#4065)."""

import os
import re
import sys

from process import Env, failures


GUARDED = b"""#ifdef __has_cpp_attribute
ifdef_present
#else
ifdef_absent
#endif
#if defined(__has_cpp_attribute)
defined_present
#else
defined_absent
#endif
#if defined __has_cpp_attribute
#if __has_cpp_attribute(gnu::may_alias)
guarded_supported
#else
guarded_unavailable
#endif
#else
guarded_absent
#endif
"""
DIRECT = b"""#if __has_cpp_attribute(gnu::may_alias)
direct_supported
#else
direct_unavailable
#endif
"""
EMBED = b'#embed "bytes.bin" prefix(__has_cpp_attribute)\n'
MARKER = re.compile(rb'^# [0-9]+ "')


def body(stdout):
    return b' '.join(line for line in stdout.splitlines() if not MARKER.match(line)).split()


def check_probes(world):
    root = world.scope / 'probe.input'
    header = world.scope / 'probe.h'
    root.write_bytes(b'#include "probe.h"\n')
    (world.scope / 'bytes.bin').write_bytes(b'A')

    def edit(content):
        incoming = header.with_suffix('.incoming')
        incoming.write_bytes(content)
        incoming.replace(header)

    def compare(language, profile):
        standard = 'c23' if language == 'c' else 'c++26'
        args = ['-x', language, f'-std={standard}', f'-fcompat={profile}',
                '-pedantic-errors', '-nostdinc', '-E', root.name]
        cold = world.cxx(args, world.scope, world.cold)
        resident = world.cxx(args, world.scope, world.daemon)
        assert cold == resident, (args, cold, resident)
        return cold

    def accepts(outcome, expected):
        status, stdout, diagnostics = outcome
        assert status == 0 and not diagnostics and body(stdout) == expected.split(), outcome
        assert any(MARKER.match(line) and line.endswith(b'"./probe.h"') for line in stdout.splitlines()), outcome

    def rejects(outcome, column, message):
        expected = f'probe.h:1:{column}: error: {message}'.encode()
        errors = [line for line in outcome[2].splitlines() if b': error:' in line]
        assert outcome[0] == 1 and len(errors) == 1 and errors[0].endswith(expected), outcome

    pid = None
    for profile in ('spec', 'gcc', 'clang'):
        c_visible = profile == 'gcc'
        c_guarded = (b'ifdef_present defined_present guarded_unavailable' if c_visible
                     else b'ifdef_absent defined_absent guarded_absent')
        cpp_guarded = b'ifdef_present defined_present guarded_supported'

        edit(GUARDED)
        original = compare('c', profile)
        accepts(original, c_guarded)
        if pid is None:
            pid = world.pid()
        accepts(compare('c++', profile), cpp_guarded)
        assert compare('c', profile) == original, profile

        edit(DIRECT)
        direct = compare('c', profile)
        if c_visible:
            accepts(direct, b'direct_unavailable')
        else:
            rejects(direct, DIRECT.splitlines()[0].index(b'(') + 1, 'invalid token in a preprocessor expression')
        accepts(compare('c++', profile), b'direct_supported')
        assert compare('c', profile) == direct, profile

        edit(EMBED)
        embed = compare('c', profile)
        if not c_visible:
            accepts(embed, b'__has_cpp_attribute 65')
        else:
            rejects(embed, EMBED.index(b'__has_cpp_attribute') + 1,
                    'conditional operator is not permitted in this embed operand')
        rejects(compare('c++', profile), EMBED.index(b'__has_cpp_attribute') + 1,
                'conditional operator is not permitted in this embed operand')

        edit(GUARDED)
        assert compare('c', profile) == original, profile
        accepts(compare('c++', profile), cpp_guarded)
        world.same_daemon(f'C++ attribute probe in {profile}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_probes(world)
    finally:
        world.close()
    sys.exit(bool(failures))
