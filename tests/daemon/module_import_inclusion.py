"""Compare C++ pp-import and C text preprocessing in a resident daemon."""

from pathlib import Path
import re
import sys

from process import Env


def c_text_dispatch(world):
    root = world.scope / 'text-dispatch'
    root.mkdir()
    source = root / 'same.input'
    header = root / 'unit.h'
    header_text = '#ifdef __cplusplus\n#define FROM_HEADER 67\n#else\n#define FROM_HEADER 41\n#endif\n'
    c_text = (
        'import "unit.h";\n'
        'int from_import = FROM_HEADER;\n'
        '#define HEADER(name) <name.h>\n'
        '#include HEADER(unit)\n'
        'int from_direct = FROM_HEADER;\n'
        '#undef FROM_HEADER\n'
        '#undef HEADER\n'
        '#define HEADER(name, suffix) <name ## suffix.h>\n'
        '#include HEADER(unit,)\n'
        'int from_paste = FROM_HEADER;\n'
        '#define and 73\n'
        '#define JOIN(a, b) a ## b\n'
        'int pasted_keyword = JOIN(a,nd);\n'
        '#define export int\n'
        '#define module c_words\n'
        '#define import 59\n'
        'export module = import;\n'
    )
    cpp_direct = '#define HEADER(name) <name.h>\nexport import HEADER(unit);\nint from_import = FROM_HEADER;\n'
    cpp_pasted = ('#define HEADER(name, suffix) <name ## suffix.h>\nexport import HEADER(unit,);\n'
                  'int from_import = FROM_HEADER;\n')
    macro = '#define ADD(x, ...) x __VA_OPT__(+ __VA_ARGS__)\n'
    renamed = '#define ADD(y, ...) y __VA_OPT__(+ __VA_ARGS__)\n'
    (root / 'add.h').write_text(macro)
    (root / 'renamed.h').write_text(renamed)
    header.write_text(header_text)
    resident_pid = world.pid()

    def compare(mode, language, text, action='-E'):
        incoming = source.with_suffix('.incoming')
        incoming.write_text(text)
        incoming.replace(source)
        args = ['-ffreestanding', '-nostdinc', '-I.', f'-fcompat={mode}', action, '-x', language, source.name]
        cold, resident = (world.cxx(args, root, env) for env in (world.cold, world.daemon))
        assert cold == resident, (mode, language, text, cold, resident)
        return cold

    def check_textual_redefinition(mode):
        include = '#include "add.h"\n'
        use = 'int sum = ADD(40, 2);\n'
        for definition in (macro, '#undef ADD\n' + renamed):
            status, output, diagnostics = compare(mode, 'c', include + definition + use)
            assert status == 0 and not diagnostics and re.search(rb'int sum = 40\s*\+\s*2;', output), output
        status, _, diagnostics = compare(mode, 'c', include + renamed + use)
        assert status == 1 and diagnostics.count(b': error:') == 1, diagnostics
        assert b'same.input:2:9: error: macro redefined with a different replacement list' in diagnostics, diagnostics

    for mode in ('spec', 'gcc', 'clang'):
        status, original, diagnostics = compare(mode, 'c', c_text)
        assert status == 0 and not diagnostics, (mode, diagnostics)
        assert b'import "unit.h";' in original and b'int from_import = FROM_HEADER;' in original, original
        assert b'int from_direct = 41;' in original and b'int from_paste = 41;' in original, original
        assert re.search(rb'int\s+pasted_keyword\s*=\s*73;', original), original
        assert re.search(rb'int\s+c_words\s*=\s*59;', original), original
        check_textual_redefinition(mode)

        status, text, diagnostics = compare(mode, 'c++', cpp_direct)
        expected = b'FROM_HEADER' if mode == 'gcc' else b'67'
        assert status == 0 and not diagnostics and b'int from_import = ' + expected + b';' in text, (mode, text, diagnostics)
        cpp = compare(mode, 'c++', cpp_pasted)
        assert cpp[0] == 0 and not cpp[2] and b'int from_import = 67;' in cpp[1], cpp
        cpp_rename = compare(mode, 'c++',
                             'import "add.h";\nimport "renamed.h";\nint sum = ADD(40, 2);\n')
        if mode == 'clang':
            assert cpp_rename[0] == 0 and not cpp_rename[2] and re.search(rb'int sum = 40\s*\+\s*2;', cpp_rename[1]), cpp_rename
        else:
            assert cpp_rename[0] == 1 and b'macro' in cpp_rename[2], cpp_rename

        header.write_text(header_text.replace('41', '53'))
        status, edited, diagnostics = compare(mode, 'c', c_text)
        assert status == 0 and not diagnostics and edited != original, (mode, diagnostics)
        assert b'int from_direct = 53;' in edited and b'int from_paste = 53;' in edited, edited
        assert compare(mode, 'c++', cpp_pasted) == cpp, mode
        check_textual_redefinition(mode)

        bad_line = 'int bad = ONE(1, 345);'
        header.write_text(header_text.replace('#define FROM_HEADER 41',
                                              '#define ONE(x) x\n' + bad_line))
        status, _, diagnostics = compare(mode, 'c', '#include "unit.h"\n')
        column = bad_line.index('345') + 1
        assert status == 1 and diagnostics.count(b': error:') == 1, diagnostics
        assert f"unit.h:5:{column}: error: macro 'ONE' expects 1 argument, but received 2".encode() in diagnostics, diagnostics
        assert b'unit.h:4:9: note: macro defined here' in diagnostics, diagnostics
        assert compare(mode, 'c++', cpp_pasted) == cpp, mode

        header.write_text(header_text)
        assert compare(mode, 'c', c_text) == (0, original, b''), mode
        assert compare(mode, 'c++', cpp_pasted) == cpp, mode
        accepted = 'int class(int input) { static int saved = 41; return saved; }\n'
        rejected = accepted.replace('= 41;', '= input;')
        assert compare(mode, 'c', accepted, '-fsyntax-only') == (0, b'', b''), mode
        status, output, diagnostics = compare(mode, 'c', rejected, '-fsyntax-only')
        column = rejected.rindex('input') + 1
        expected = f'same.input:1:{column}: error: C block static initializer requires an integer constant expression'.encode()
        assert status == 1 and not output and expected in diagnostics, (mode, status, output, diagnostics)
        assert compare(mode, 'c', accepted, '-fsyntax-only') == (0, b'', b''), mode

    assert world.pid() == resident_pid, 'a language switch replaced the resident daemon'


def main():
    world = Env(str(Path(sys.argv[1]).resolve()))
    root = world.scope
    try:
        (root / 'value.h').write_text('#define OBSERVED 42\n')
        (root / 'outer.h').write_text('#include "inner.h"\n')
        (root / 'inner.h').write_text('import "value.h";\nimport dependency;\n')
        source = root / 'example.cppm'
        include = '#include "outer.h"\n'
        declaration = 'export module example;\n'
        purview = declaration + include
        for mode in ('spec', 'gcc', 'clang'):
            for prefix in (include, purview, 'module;\n' + include + declaration, purview,
                           declaration + 'module :private;\n' + include, purview):
                incoming = source.with_suffix('.incoming')
                incoming.write_text(prefix + 'int value = OBSERVED;\n')
                incoming.replace(source)
                for stage in ('-E', '-fsyntax-only'):
                    args = ['-std=c++26', f'-fcompat={mode}', stage, source.name]
                    cold, resident = (world.cxx(args, root, env) for env in (world.cold, world.daemon))
                    assert cold == resident, (mode, stage, prefix, cold, resident)
                    status, output, diagnostics = cold
                    expected = prefix == purview and (mode == 'spec' or (mode == 'gcc' and stage != '-E'))
                    message = b'an import in named module purview cannot come from file inclusion'
                    assert diagnostics.count(message) == (2 if expected else 0), (mode, stage, prefix, cold)
                    if expected:
                        assert status == 1 and b'inner.h:1:1:' in diagnostics and b'inner.h:2:1:' in diagnostics, cold
                    if stage == '-E':
                        assert status == int(expected) and b'int value = 42;' in output, cold
        c_text_dispatch(world)
    finally:
        world.close()


if __name__ == '__main__':
    main()
