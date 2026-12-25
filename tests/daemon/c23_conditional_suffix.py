"""Check C23 directive and ordinary numeric tokens (#3487, #3604, #4031, #4072)."""

import os
import re
import sys

from process import Env, failures


TAIL = b'kept_suffix_branch\n#else\nother_suffix_branch\n#endif\n'
C_VALID = b'#if 0x1wb == 1 && 0b11WBU == 3 && 2ULL > 1\n'
CXX_VALID = b'#if 3zu == 3uz && 3z == 3\n'
CASES = (
    ('size suffix', b'#if (0b11z)\n', 1, 10, 'z'),
    ('unsigned size suffix', b'#if 1uz\n', 1, 6, 'u'),
    ('mixed bit-precise suffix', b'#if 1wB\n', 1, 6, 'w'),
    ('mixed long-long suffix', b'#if 1lL\n', 1, 6, 'l'),
    ('#elif operand', b'#if 0\n#elif 0b11z\n', 2, 11, 'z'),
    ('short-circuited operand', b'#if 0 && 1z\n', 1, 11, 'z'),
    ('LF splice', b'#if 0b11\\\nz\n', 2, 1, 'z'),
    ('CRLF splice', b'#if 0b11\\\r\nz\n', 2, 1, 'z'),
    ('macro replacement', b'#define VALUE 0b11z\n#if VALUE\n', 1, 19, 'z'),
    ('forwarded macro argument', b'#define PASS(x) x\n#if PASS(0b11\\\nz)\n', 3, 1, 'z'),
    ('pasted suffix', b'#define JOIN(a, b) a ## b\n#if JOIN(0b11, z)\n', 2, 16, 'z'),
)
WIDTH_CASES = b'''#if 1wb - 2 < 0 && !(1uwb - 2 < 0) && 1uWB + 1WBU == 2
signedness
#endif
#if 0xffffffffffffffffuWB == 0xffffffffffffffffULL
unsigned_limit
#endif
#if 0
unselected
#elif 0x7fffffffffffffffwb == 0x7fffffffffffffffLL
signed_limit
#endif
#if __has_embed("bytes.bin" limit(1uwb)) == __STDC_EMBED_FOUND__
resource_found
#endif
#embed "bytes.bin" limit((1uwb - 2 < 0) ? 1 : 2)
'''
MARKER = re.compile(rb'^# [0-9]+ "')


def body_tokens(stdout):
    return re.findall(rb'\w+|\S', b' '.join(line for line in stdout.splitlines() if not MARKER.match(line)))


def check_conditional_suffixes(world):
    source = world.scope / 'suffix-root.input'
    header = world.scope / 'conditional-suffix.h'
    replacement = world.scope / 'replacement.h'
    source.write_text(f'#include "{header.name}"\n')
    (world.scope / 'bytes.bin').write_bytes(b'ABC')
    replacement.write_bytes(b'#define EXTERNAL 0b11z\n')

    def edit(content):
        incoming = header.with_suffix('.incoming')
        incoming.write_bytes(content)
        incoming.replace(header)

    def compare(language, profile, action='-E'):
        standard = 'c23' if language == 'c' else 'c++26'
        args = ['-ffreestanding', '-nostdinc', '-I.', '-x', language, f'-std={standard}',
                f'-fcompat={profile}', action, source.name]
        cold = world.cxx(args, world.scope, world.cold)
        resident = world.cxx(args, world.scope, world.daemon)
        assert resident == cold, (args, cold, resident)
        return cold

    def valid(language, profile, expected=b'kept_suffix_branch'):
        outcome = compare(language, profile)
        status, stdout, diagnostics = outcome
        assert status == 0 and not diagnostics, (profile, language, outcome)
        assert any(MARKER.match(line) and header.name.encode() in line for line in stdout.splitlines()), outcome
        assert body_tokens(stdout) == body_tokens(expected), (profile, language, outcome)
        return outcome

    def rejects(profile, name, line, column, message):
        outcome = compare('c', profile)
        errors = [entry for entry in outcome[2].splitlines() if b': error:' in entry]
        expected = f'{header.name}:{line}:{column}: error: {message}'.encode()
        assert outcome[0] == 1 and len(errors) == 1 and errors[0].endswith(expected), (profile, name, outcome)
        return outcome

    def suffix_error(suffix):
        return f"invalid preprocessing number: '{suffix}' cannot follow the literal"

    pid = None
    for profile in ('spec', 'gcc', 'clang'):
        edit(C_VALID + TAIL)
        original = valid('c', profile)
        if pid is None:
            pid = world.pid()

        edit(CXX_VALID + TAIL)
        valid('c++', profile)
        for name, condition, line, column, first_suffix in CASES:
            assert chr(condition.splitlines()[line - 1][column - 1]) == first_suffix, name
            edit(condition + TAIL)
            rejected = rejects(profile, name, line, column, suffix_error(first_suffix))
            if first_suffix in ('z', 'u'):
                expected = b'other_suffix_branch' if name == 'short-circuited operand' else b'kept_suffix_branch'
                valid('c++', profile, expected)
                assert compare('c', profile) == rejected, (profile, name)

        edit(b'#include "replacement.h"\n#if EXTERNAL\n' + TAIL)
        rejects(profile, 'cross-file macro replacement', 2, 5, suffix_error('z'))
        valid('c++', profile)
        edit(b'#if 0\n#if 1z\nwrong\n#endif\n#endif\n' + C_VALID + TAIL)
        valid('c', profile)

        edit(WIDTH_CASES)
        valid('c', profile, b'signedness unsigned_limit signed_limit resource_found 65, 66')
        edit(b'#if 0x8000000000000000wb\n' + TAIL)
        rejects(profile, 'signed bit-precise range', 1, 5,
                'signed bit-precise integer exceeds the supported intmax_t range in a preprocessor expression')
        edit(b'#if 0x10000000000000000uwb\n' + TAIL)
        rejects(profile, 'literal scanner range', 1, 5,
                'bit-precise integer exceeds the supported 64-bit literal value range')
        edit(b'#embed "bytes.bin" limit(1wB)\n')
        rejected = rejects(profile, 'malformed embed limit', 1, 27, suffix_error('w'))
        assert not body_tokens(rejected[1]), rejected
        edit(b'#define JOIN(a, b) a ## b\n#embed "bytes.bin" limit(JOIN(1, z))\n')
        rejects(profile, 'pasted embed limit', 2, 34, suffix_error('z'))
        valid('c++', profile, b'65')
        edit(b'#if __has_embed("bytes.bin" limit(1z))\n' + TAIL)
        rejects(profile, 'malformed probe limit', 1, 36, suffix_error('z'))
        valid('c++', profile)

        condition = b'#if QUOTA - 2 < 0\nsigned_quota\n#else\nunsigned_quota\n#endif\n'
        for suffix, expected in ((b'wb', b'signed_quota'), (b'uwb', b'unsigned_quota'),
                                 (b'wB', None), (b'wb', b'signed_quota')):
            edit(b'#define QUOTA 1' + suffix + b'\n' + condition)
            if expected is None:
                rejects(profile, 'malformed quota replacement', 1, 16, suffix_error('w'))
            else:
                valid('c', profile, expected)

        edit(C_VALID + TAIL)
        assert valid('c', profile) == original, profile
        accepted = C_VALID + b'int selected(void) { return 0b11; }\n#else\n#error wrong numeric branch\n#endif\n'
        rejected = accepted.replace(b'return 0b11;', b'return 0b11wb;')
        edit(accepted)
        assert compare('c', profile, '-fsyntax-only') == (0, b'', b''), profile
        edit(rejected)
        status, stdout, diagnostics = compare('c', profile, '-fsyntax-only')
        column = rejected.splitlines()[1].index(b'0b11wb') + 1
        expected = f'{header.name}:2:{column}: error: invalid or unsupported C expression'.encode()
        assert status == 1 and not stdout and expected in diagnostics, (profile, status, stdout, diagnostics)
        edit(accepted)
        assert compare('c', profile, '-fsyntax-only') == (0, b'', b''), profile
        world.same_daemon(f'C23 conditional suffixes in {profile}', pid)


def check_ordinary_suffix_locations(world):
    source = world.scope / 'numeric-suffix.input'
    definition = world.scope / 'number-definition.h'
    include = b'#include "number-definition.h"\n'
    prefix = b'int inspect(void) { return '
    original = prefix + b'0b1\\\n1; }\n'

    def edit(file, text):
        incoming = file.with_suffix('.incoming')
        incoming.write_bytes(text)
        incoming.replace(file)

    def compare(language, profile, action='-fsyntax-only'):
        standard = 'c23' if language == 'c' else 'c++26'
        args = ['-ffreestanding', '-nostdinc', '-I.', '-x', language, f'-std={standard}',
                f'-fcompat={profile}', action, source.name]
        cold = world.cxx(args, world.scope, world.cold)
        resident = world.cxx(args, world.scope, world.daemon)
        assert cold == resident, (args, cold, resident)
        return cold

    def rejects(profile, file, line, column, token=b'0b11z'):
        assert file.read_bytes().splitlines()[line - 1][column - 1:column] == b'z'
        rejected = compare('c', profile)
        status, stdout, stderr = rejected
        errors = [entry for entry in stderr.splitlines() if b': error:' in entry]
        error = re.fullmatch(rb"(.+):([0-9]+):([0-9]+): error: invalid preprocessing number: 'z' cannot follow the literal",
                             errors[0]) if len(errors) == 1 else None
        assert status == 1 and not stdout and error is not None, (profile, file, rejected)
        diagnostic_file = world.scope / os.fsdecode(error[1])
        assert diagnostic_file.resolve() == file.resolve() and (int(error[2]), int(error[3])) == (line, column), (
            profile, file, line, column, rejected)
        assert compare('c++', profile) == (0, b'', b''), (profile, file)
        assert compare('c', profile) == rejected, (profile, file)
        # Phase 4 can print the fully joined preprocessing number. C's suffix
        # diagnostic belongs to ordinary token conversion.
        status, text, stderr = compare('c', profile, '-E')
        assert status == 0 and not stderr and token in body_tokens(text), (profile, file, status, text, stderr)

    pid = None
    for profile in ('spec', 'gcc', 'clang'):
        edit(source, original)
        baseline = compare('c', profile)
        assert baseline == (0, b'', b''), (profile, baseline)
        if pid is None:
            pid = world.pid()

        for text, line, column, token in (
            (b'0b11\\\nz; }\n', 2, 1, b'0b11z'),
            (b'0b\\\r\n11z; }\r\n', 2, 3, b'0b11z'),
            (b'0\\\nb1\\\r\n1z; }\n', 3, 2, b'0b11z'),
            (b'0b11z\\\nU; }\n', 1, len(prefix) + 5, b'0b11zU'),
        ):
            edit(source, prefix + text)
            rejects(profile, source, line, column, token)
        edit(source, original)
        assert compare('c', profile) == baseline, profile

        edit(definition, b'#define ID(number) number\n')
        edit(source, include + prefix + b'ID(0b11\\\nz); }\n')
        rejects(profile, source, 3, 1)

        macro_original = b'#define NUMBER 0b1\\\n1\n'
        edit(definition, macro_original)
        edit(source, include + prefix + b'NUMBER; }\n')
        before_edit = compare('c', profile)
        assert before_edit == baseline, profile
        edit(definition, b'#define NUMBER 0b11\\\nz\n')
        rejects(profile, definition, 2, 1)
        edit(definition, b'\r\n\r\n#define NUMBER 0b\\\r\n11z\r\n')
        rejects(profile, definition, 4, 3)
        edit(definition, macro_original)
        assert compare('c', profile) == before_edit, profile
        world.same_daemon(f'C23 ordinary suffix locations in {profile}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_conditional_suffixes(world)
        check_ordinary_suffix_locations(world)
    finally:
        world.close()
    sys.exit(bool(failures))
