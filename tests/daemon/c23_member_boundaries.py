"""C23 nested member identity and rounded double array member edits (#5009–5010)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


ANONYMOUS = 'struct S { union { struct { int x; }; }; };\n'
SIBLINGS = 'struct S { union { struct { int x; }; }; union { struct { int y; }; }; };\n'
NAMED = 'struct S { union { struct { int x; } w; }; };\n'
MAXIMUM = '1.7976931348623157e308'
DOUBLE = """struct Box { double a[2]; };
struct Box box;
int main(void) {
    struct Box *p = &box;
    p->a[0] = 8.;
    p->a[1] = LITERAL;
    if (p->a[1] != LITERAL) return 1;
    if (p->a[0] != 8.) return 2;
    if (p->a[1] EXPECTED) return 0;
    return 3;
}
"""


def records(world, target, profile, flags):
    header = world.scope / 'first.h'
    source = world.scope / 'second.c'

    def repeat(first, second, reject=False):
        header.write_text(first)
        text = '#include "first.h"\n' + second
        if reject:
            check_error(world, source, text, flags, 'struct S', 'S')
            return
        field = 's.w.x' if first == NAMED else 's.x'
        text += f'struct S s;\nint main(void) {{ {field} = 17; return {field} + sizeof(struct S); }}\n'
        binary = valid(world, source, text, flags)
        observe(world, target, profile, [source], 25 if first == SIBLINGS else 21)
        return binary

    before = repeat(ANONYMOUS, ANONYMOUS)
    larger = repeat(SIBLINGS, SIBLINGS)
    assert larger != before, flags
    # #4074: Clang alone accepts two matching tagless types for a named field.
    repeat(NAMED, NAMED, reject=profile != 'clang')
    repeat(ANONYMOUS, ANONYMOUS.replace('int x', 'long x'), reject=True)
    assert repeat(SIBLINGS, SIBLINGS) == larger, flags
    assert repeat(ANONYMOUS, ANONYMOUS) == before, flags


def doubles(world, target, profile, flags):
    source = world.scope / 'double.c'

    def run(literal, expected, warning=None):
        text = DOUBLE.replace('LITERAL', literal).replace('EXPECTED', expected)
        (status, diagnostics, binary), _ = compile_pair(world, source, text, flags)
        assert status == 0 and binary, (flags, diagnostics)
        if warning:
            assert diagnostics.count(': warning:') == 2, diagnostics
            for n, line in enumerate(text.splitlines(), 1):
                if literal in line:
                    where = f'{source.name}:{n}:{line.index(literal) + 1}'
                    assert f'{where}: warning: floating-point literal {warning}' in diagnostics, diagnostics
        else:
            assert not diagnostics, diagnostics
        observe(world, target, profile, [source], 0)
        return binary

    maximum = run(MAXIMUM, '!= 0.')
    overflow = run('1e9999', '!= ' + MAXIMUM, 'overflows')
    tiny = run('5e-324', '!= 0.')
    warning = None if profile == 'spec' else 'is too small for'
    zero = run('1e-9999', '== 0.', warning)
    assert len({maximum, overflow, tiny, zero}) == 4, flags
    # Alternate decimals rounding to the same binary64 value must emit the same code.
    assert run('1.797693134862315708145274237317e308', '!= 0.') == maximum, flags
    assert run('4.9406564584124654e-324', '!= 0.') == tiny, flags
    assert run('0.', '== 0.') == zero, flags
    locked = DOUBLE.replace('double a', 'const double a').replace('LITERAL', '8.').replace('EXPECTED', '== 8.')
    check_error(world, source, locked, flags, 'p->a[0] = 8.', '=')
    assert run('1e-9999', '== 0.', warning) == zero, flags
    assert run(MAXIMUM, '!= 0.') == maximum, flags


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 member checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        pid = None
        for target in TARGETS:
            for profile in C_PROFILES:
                flags = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
                records(world, target, profile, flags)
                if pid is None:
                    pid = world.pid()
                doubles(world, target, profile, flags)
                world.same_daemon(f'C23 member boundaries {target}/{profile}', pid)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
