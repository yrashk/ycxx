"""C23 static tables and pointer guards, cold and resident traces (#3988, #3928)."""

import json
import os
from pathlib import Path
import platform
import re
import sys

from c23_native_activation import driver_image, execute
from process import Env, failures


FIXTURES = Path(__file__).resolve().parents[1] / 'own/c23/expressions'
C_PROFILES = ('spec', 'gcc', 'clang')
TARGETS = ('x86_64-unknown-linux-gnu', 'aarch64-unknown-linux-gnu', 'arm64-apple-darwin')
BRANCH = re.compile(r'  cond_br %\d+ (\^\d+)\(%\d+\), (\^\d+)\(%\d+\)')
JUMP = re.compile(r'  br (\^\d+)\(%\d+\)')
IDS = re.compile(r'%\d+|\^\d+|\bT\d+|#\d+|@\d+')
FIRST_PARAM = re.compile(r'^\^\d+\(%\d+: !state, %\d+: (T\d+)', re.M)


def normalize_ir(fragment):
    # Independent compiler requests can intern different IDs.
    ids = {}
    return IDS.sub(lambda match: ids.setdefault(match[0], f'{match[0][0]}{len(ids)}'), fragment)


def compile_pair(world, source, text, options, *, syntax_only=False):
    source.write_text(text)
    output = source.with_suffix('.o')
    action = ['-fsyntax-only', source.name] if syntax_only else ['-c', source.name, '-o', output.name]
    outcomes = []
    for env in (world.cold, world.daemon):
        output.unlink(missing_ok=True)
        status, stdout, stderr = world.cxx(
            ['--trace-engine=json', '-ffreestanding', '-O0', *options, *action], world.scope, env,
        )
        assert not stdout, stdout
        events = [json.loads(line) for line in stderr.splitlines()]
        [summary] = [event for event in events if 'exit_status' in event]
        assert status == summary['exit_status'], summary
        outcomes.append((status, summary['diagnostics'], output.read_bytes() if output.exists() else None, events))
    cold, resident = outcomes
    assert cold[:3] == resident[:3], (options, cold[:2], resident[:2])
    return cold[:3], (cold[3], resident[3])


def loop_ir(value):
    blocks = {}
    for line in value.splitlines():
        if line.startswith('^'):
            block = blocks[line.split('(', 1)[0]] = [line]
        elif line.startswith('  '):
            block.append(line)
    for head, lines in blocks.items():
        edges = BRANCH.fullmatch(lines[-1])
        if not edges:
            continue
        body, exit_block = edges.groups()
        back = JUMP.fullmatch(blocks[body][-1])
        if back and back[1] == head:
            return normalize_ir('\n'.join(lines + blocks[body] + blocks[exit_block]))
    raise AssertionError(f'expected a conditional head and a body with a back edge in {value}')


def marker_positions(text, markers, *, line_start=False):
    return {
        (line, written.index(marker) + 1): marker
        for line, written in enumerate(text.splitlines(), 1)
        for marker in markers
        if marker in written and (not line_start or written.lstrip().startswith(marker))
    }


def check_l1(source, traces, functions, expected, fragment):
    values = {}
    for index, events in enumerate(traces):
        positions = set()
        seen = set()
        for event in events:
            if event.get('kind') != 'FunctionIr' or event.get('key') not in functions or not event.get('value'):
                continue
            name = event['key']
            seen.add(name)
            value = fragment(event['value'])
            assert values.setdefault(name, value) == value, (name, value, values)
            if 'value_annotations' in event:
                annotations = event['value_annotations']
                positions.update(
                    (span['src_line'], span['src_column']) for span in annotations['spans']
                    if span['kind'] == 'source_span' and annotations['files'][span['file']].endswith(source.name)
                )
        if index == 0 or positions:
            assert expected.keys() <= positions, (source.name, {pos: expected[pos] for pos in expected.keys() - positions})
        if index == 0:
            assert seen == set(functions), seen
    return values


def check_valid(world, source, text, options, functions, expected, fragment):
    (status, diagnostics, binary), traces = compile_pair(world, source, text, options)
    assert status == 0 and not diagnostics and binary, (options, status, diagnostics)
    return binary, check_l1(source, traces, functions, expected, fragment)


def check_error(world, source, text, options, written, token, message=None, *, syntax_only=False):
    [(line, spelling)] = [(i, s) for i, s in enumerate(text.splitlines(), 1) if written in s]
    column = spelling.index(written) + written.index(token) + 1
    expected = f'{source.name}:{line}:{column}: error:'
    if message:
        expected += f' {message}'
    (status, diagnostics, binary), traces = compile_pair(world, source, text, options, syntax_only=syntax_only)
    assert status == 1 and binary is None, (options, status, diagnostics)
    assert expected in diagnostics, diagnostics
    for events in traces:
        assert any(event.get('error_here') and event.get('errors') == diagnostics for event in events), events


ARRAY_LOOKUPS = ('lookup_first', 'lookup_second', 'lookup_loop')
ARRAY_READ_IR = re.compile(r'^  (%\d+): (T\d+) = (global|ptr_member|ptr_add|load|xor) ?([^\n]*)', re.M)


def check_static_array_ir(functions):
    for name, ir in functions.items():
        if name == 'lookup_loop':
            fragment = loop_ir(ir)
            assert ' = ptr_add ' in fragment, ir
        values = {
            value: (kind, op, re.findall(r'%\d+', operands))
            for value, kind, op, operands in ARRAY_READ_IR.findall(ir)
        }
        [(address, [base, index])] = [(value, inputs) for value, (_, op, inputs) in values.items() if op == 'ptr_add']
        parent = values[base]
        if parent[1] == 'ptr_member':
            [base] = parent[2]
        assert values[base][1] == 'global', ir
        wide = FIRST_PARAM.search(ir)[1]
        assert values[index][:2] == (wide, 'xor' if name == 'lookup_second' else 'load'), ir
        [kind] = [kind for kind, op, inputs in values.values() if op == 'load' and inputs[-1] == address]
        assert kind != wide, ir


def static_array_errors():
    invalid = 'invalid or unsupported C expression'
    declaration = 'unsigned long probe(unsigned long index)'
    prefix = 'static const unsigned int table'
    default = f'{prefix}[2] = {{17U}};'
    explicit = 'C block static array requires an explicit integer constant bound'
    positive = 'C block static array bound must be positive'
    for fragment, written, token, message in (
        (f'{prefix}[] = {{}};', 'table[]', ']', explicit),
        (f'{prefix}[0] = {{17U}};', 'table[0]', '0', positive),
        (f'{prefix}[-1] = {{17U}};', 'table[-1]', '-1', positive),
        (f'{prefix}[18446744073709551615UL] = {{17U}};', '[18446744073709551615UL]', '18446744073709551615UL',
         'C block static array bound exceeds the target object size limit'),
        (f'{prefix}[4294967296UL] = {{17U}};', '[4294967296UL]', '4294967296UL',
         'C block static array initializer exceeds the dense storage limit'),
        (f'{prefix}[index] = {{17U}};', 'table[index]', 'index', explicit),
        (f'{prefix}[1] = {{17U, 99U}};', '17U, 99U', '99U', 'excess elements in C block static array initializer'),
        (f'{prefix}[2] = {{17U, index}};', '17U, index', 'index',
         'C block static array requires integer constant initializer elements'),
    ):
        yield f'{declaration} {{ {fragment} return table[0UL]; }}', written, token, message
    yield (f'{declaration} {{ {default} return table[index; }}', 'table[index;', ';', invalid)
    yield (f'unsigned long probe(const unsigned char *bytes) {{ {default} return table[bytes]; }}',
           'table[bytes]', '[', invalid)

    # C's array-to-pointer conversion does not produce an integer operand.
    array = 'static const unsigned int a[2] = {3, 4};'
    yield (f'unsigned long f(void) {{ {array} unsigned int v = a; return v; }}',
           'v = a;', 'a', 'unsupported C local initializer')
    yield (f'unsigned long f(void) {{ {array} return a; }}',
           'return a;', 'a', invalid)
    yield (f'unsigned long f(unsigned long n) {{ {array} unsigned int v = 0; '
           'while (n) { v = a; n = n - 1UL; } return v; }',
           'v = a;', 'a', invalid)
    yield (f'unsigned long f(unsigned long n) {{ {array} unsigned int v = 0; '
           'for (; n; v = a) n = n - 1UL; return v; }',
           'v = a)', 'a', invalid)
    yield (f'unsigned long f(void) {{ {array} while (~a) break; return 0; }}',
           '~a', 'a', invalid)


POINTER_GUARD = (
    '#include "early-value.h"\n'
    'typedef int Bytes;\n'
    'unsigned long select_residue(const unsigned char *Bytes, unsigned long input) {\n'
    '    unsigned long residue = input % 11;\n'
    '    if (!Bytes)\n'
    '        return EARLY_VALUE;\n'
    '    return ((residue));\n'
    '}\n'
    'unsigned long array_guard(void) {\n'
    '    static const unsigned int a[2] = {3, 4};\n'
    '    while (a) return a[0];\n'
    '    return 0;\n'
    '}\n'
)


def check_pointer_guards(world):
    source = world.scope / 'pointer_guard.c'
    header = world.scope / 'early-value.h'
    moved = '\n' + POINTER_GUARD
    pid = world.pid()
    for profile in C_PROFILES:
        options = ['-std=c23', f'-fcompat={profile}']

        def valid(text):
            marks = marker_positions(text, ('if (', 'return ', 'while ('), line_start=True)
            return check_valid(world, source, text, options, ('select_residue', 'array_guard'), marks, normalize_ir)

        header.write_text('#define EARLY_VALUE (17)\n')
        original = valid(POINTER_GUARD)
        wrapped = valid(moved)
        header.write_text('#define EARLY_VALUE ((19))\n')
        changed = valid(moved)
        assert changed[0] != wrapped[0], profile
        assert valid(moved.replace('!Bytes', 'Bytes'))[0] != changed[0], profile
        for operand, token in (('!missing', 'missing'), ('~Bytes', 'Bytes'), ('Bytes % 3', 'Bytes')):
            check_error(world, source, moved.replace('!Bytes', operand), options,
                        f'if ({operand})', token, 'invalid or unsupported C expression')
        header.write_text('#define EARLY_VALUE (17)\n')
        assert valid(moved) == wrapped, profile
        assert valid(POINTER_GUARD) == original, profile
        world.same_daemon(f'C23 pointer and unsigned-long returns in {profile}', pid)


# N3096 6.2.7, 6.7.10 and 6.9.2 (#4183). Change the initializer and
# the bound independently. Index the array before the definition completes its type.
def check_writable_arrays(world):
    source = world.scope / 'writable-array.c'
    cxx = source.with_suffix('.cpp')
    original = ('extern int rows[];\n'
                'int update(int i) { rows[i] = 5; return rows[0]; }\n'
                'int rows[3] = {-7, 9,};\n')
    edited = original.replace('-7', '-8')
    larger = edited.replace('[3]', '[4]')
    invalid = edited.replace('[3]', '[1]')
    control = original.replace('int update', 'extern "C" int update')
    pid = world.pid()
    for profile in C_PROFILES:
        options = ['-std=c23', f'-fcompat={profile}']

        def image(text):
            (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
            assert status == 0 and not diagnostics and binary, (profile, text, diagnostics)
            return binary

        before = image(original)
        changed = image(edited)
        assert changed != before, profile
        assert image(larger) != changed, profile
        for text in (invalid, '\n' + invalid):
            check_error(world, source, text, options, '9,}', '9', 'excess elements in C array initializer')
        assert image(edited) == changed, profile
        assert image(original) == before, profile
        check_valid(world, cxx, control, ['-std=c++26', f'-fcompat={profile}'], ('update',), {}, normalize_ir)
        world.same_daemon(f'C23 writable file-scope arrays in {profile}', pid)


# N3096 §§6.2.2, 6.2.4, 6.7.10 (#4217). Same-spelled arrays have
# separate storage. Each update must survive the next entry to its block.
def check_writable_block_arrays(world):
    source = world.scope / 'block-tables.c'
    original = """typedef unsigned short Slot;
unsigned int left(unsigned int step) {
    static unsigned int table[2] = {17U, 0x12345678U};
    table[0] = table[0] + step;
    return table[0];
}
int right(int step) {
    static int table[2];
    table[0] = table[0] + step;
    return table[0];
}
int third(int step) {
    static Slot table[2] = {};
    table[0] = table[0] + step;
    return table[0];
}
int main(void) {
    left(1);
    if (right(3) != 3 || third(5) != 5) return 1;
    if (right(4) != 7 || third(6) != 11) return 2;
    return left(2);
}
"""
    edited = original.replace('17U', '18U')
    broken = edited.replace('18U', 'step')
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def inspect(text, start):
                binary, ir = check_valid(world, source, text, options, ('left', 'right', 'third'), {}, normalize_ir)
                # All three targets use little-endian 32-bit unsigned int.
                assert start.to_bytes(4, 'little') + bytes.fromhex('78563412') in binary, options
                # PARITY: by design: execute this native ELF only on its matching Linux host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'block-tables'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, start + 3)
                return binary, ir

            first = inspect(original, 17)
            changed = inspect(edited, 18)
            assert first[0] != changed[0] and first[1] == changed[1], options
            check_error(world, source, broken, options, '{step,', 'step',
                        'C block static array requires integer constant initializer elements')
            assert inspect(original, 17) == first, options
            world.same_daemon(f'C23 writable block arrays in {profile}/{target}', pid)


def check_static_arrays(world):
    source = world.scope / 'static-array.c'
    cxx = source.with_suffix('.cpp')
    original = (FIXTURES / 'static-uint-array/lookups.h').read_text()
    control = re.sub(r'^unsigned long ', 'extern "C" unsigned long ', original, flags=re.M)
    # N3096 §6.7.10. Infer the same five slots from the last designator.
    edited = '\n' + original.replace('table[2 + 3]', 'table[]').replace('3U + 4U', '3U + 5U, [4] = 0U')
    markers = ('return table', 'return (table', 'total = total + table')
    original_positions = marker_positions(original, markers, line_start=True)
    edited_positions = marker_positions(edited, markers, line_start=True)
    source.write_text('int warmup(void) { return 0; }\n')
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            shared = [f'--target={target}', f'-fcompat={profile}']
            c_options = ['-std=c23', *shared]
            cxx_options = ['-std=c++26', *shared]
            before, ir = check_valid(world, source, original, c_options, ARRAY_LOOKUPS,
                                     original_positions, normalize_ir)
            _, cxx_ir = check_valid(world, cxx, control, cxx_options, ARRAY_LOOKUPS, {}, normalize_ir)
            check_static_array_ir(ir)
            check_static_array_ir(cxx_ir)
            after, after_ir = check_valid(world, source, edited, c_options, ARRAY_LOOKUPS,
                                          edited_positions, normalize_ir)
            assert before != after, shared
            check_static_array_ir(after_ir)
            if profile == 'spec':
                for text, written, token, message in static_array_errors():
                    check_error(world, source, '\n' + text, c_options, written, token, message)
                narrowing = ('unsigned long probe(unsigned long index) { '
                             'static const unsigned int table[2] = {-1}; return table[index]; }')
                check_error(world, cxx, narrowing, cxx_options, '= {-1}', '-1',
                            "narrowing conversion from 'int' to 'unsigned int' in a braced initializer",
                            syntax_only=True)
            assert check_valid(world, source, original, c_options, ARRAY_LOOKUPS,
                               original_positions, normalize_ir) == (before, ir), shared
            world.same_daemon(f'C23 block static arrays in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_static_arrays(world)
        check_pointer_guards(world)
        check_writable_arrays(world)
        check_writable_block_arrays(world)
    finally:
        world.close()
    sys.exit(bool(failures))
