"""Check C23 text and semantic source selection in the cold driver (#3416, #3419, #4061)."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


CXX_REQUIRED = 'expected_cxx'
C_ONLY = 'selected_c'
CXX_ONLY = 'selected_cxx'
CXX_MISMATCH = "'-std=c23' does not apply to c++ source"


def expect(result, status, *messages):
    headers = [line for line in result.stderr.splitlines() if 'error:' in line or 'warning:' in line]
    assert result.returncode == status and not result.stdout, result
    assert len(headers) == len(messages), result
    for header, fragments in zip(headers, messages, strict=True):
        assert all(fragment in header for fragment in fragments), result


def source_output_collisions(root, run):
    contents = b'int preserved_source() { return 19; }\n'
    source = root / 'collision.o'
    source.write_bytes(contents)
    symlink = root / 'read-alias.o'
    symlink.symlink_to(source.name)
    hardlink = root / 'hard-alias.o'
    os.link(source, hardlink)

    for operand, output in ((source, source), (symlink, source), (source, symlink), (source, hardlink)):
        flags = () if operand == source and output == source else ('-o', output.name)
        expect(run('-xc++', operand.name, *flags, action='-c'), 1,
               (f"object output '{output.name}' would overwrite source input '{operand.name}'",))
        assert all(path.read_bytes() == contents for path in (source, symlink, hardlink)), (operand, output)
        assert symlink.is_symlink() and hardlink.samefile(source), (operand, output)

    other = root / 'other.cpp'
    other.write_bytes(b'int other_source() { return 23; }\n')
    for flags in (('other.cpp', '-xc++', source.name), ('-xc++', source.name, '-xnone', 'other.cpp')):
        expect(run(*flags, action='-c'), 1, ("object output 'collision.o' would overwrite source input 'collision.o'",))
        assert source.read_bytes() == contents and not (root / 'other.o').exists(), flags

    # The output from the first source names the second input through an alias.
    # Each source has its own distinct input and output names.
    sibling = root / 'sibling.input'
    sibling.write_bytes(contents)
    output = root / 'other.o'
    output.symlink_to(sibling.name)
    for flags in (('other.cpp', '-xc++', sibling.name), ('-xc++', sibling.name, '-xnone', 'other.cpp')):
        expect(run(*flags, action='-c'), 1, ("object output 'other.o' would overwrite source input 'sibling.input'",))
        assert sibling.read_bytes() == contents and not (root / 'sibling.o').exists(), flags
        assert output.is_symlink() and output.samefile(sibling), flags

    expect(run('-xc++', source.name, '-o', 'separate.o', action='-c'), 0)
    assert (root / 'separate.o').stat().st_size and source.read_bytes() == contents

    dep_source, dep_object = root / 'dep-source.d', root / 'dep-source.o'
    dep_source.write_bytes(contents)
    original_object = b'preexisting object output\n'
    dep_object.write_bytes(original_object)
    expect(run('-xc++', dep_source.name, '-MD', action='-c'), 1,
           ("dependency output 'dep-source.d' would overwrite source input 'dep-source.d'",))
    assert dep_source.read_bytes() == contents and dep_object.read_bytes() == original_object

    executable = root / 'a.out'
    main_source = b'int main() { return 17; }\n'
    executable.write_bytes(main_source)
    expect(run('-nostdlib', '-xc++', executable.name, action=None), 1,
           ("link output 'a.out' would overwrite source input 'a.out'",))
    assert executable.read_bytes() == main_source

    interface = root / 'report.ycmi'
    module_source = b'export module report;\nexport int report_value() { return 17; }\n'
    interface.write_bytes(module_source)
    expect(run('-xc++', interface.name, action='--precompile'), 1,
           ("interface output 'report.ycmi' would overwrite source input 'report.ycmi'",))
    assert interface.read_bytes() == module_source


def normalized_source_paths(root, run):
    (root / 'tree' / 'leaf').mkdir(parents=True)
    (root / 'jump').symlink_to('tree/leaf', target_is_directory=True)
    operand = 'jump/../selected.o'
    lexical, walked = root / 'selected.o', root / 'tree' / 'selected.o'
    lexical_source = b'int normalized_source() { return 29; }\n'
    walked_source = b'#error unexpected_filesystem_traversal\n'
    lexical.write_bytes(lexical_source)
    walked.write_bytes(walked_source)
    assert (root / operand).samefile(walked) and not lexical.samefile(walked)

    expect(run('-xc++', operand, '-o', 'normalized-control.o', action='-c'), 0)
    assert (root / 'normalized-control.o').stat().st_size
    for path in (lexical, walked):
        output = path.relative_to(root).as_posix()
        expect(run('-xc++', operand, '-o', output, action='-c'), 1,
               (f"object output '{output}' would overwrite source input '{operand}'",))
        assert lexical.read_bytes() == lexical_source and walked.read_bytes() == walked_source

    escaped = root / 'escaped\nname\x1b.o'
    escaped.write_bytes(lexical_source)
    shown = r'escaped\u{a}name\u{1b}.o'
    expect(run('-xc++', escaped.name, action='-c'), 1,
           (f"object output '{shown}' would overwrite source input '{shown}'",))
    assert escaped.read_bytes() == lexical_source


def text_source_selection(root, run):
    source = root / 'text-source.input'
    source.write_text(
        '#include "context.h"\n'
        '#ifdef __cplusplus\n'
        'int text_cxx = CONTEXT;\n'
        'const char *raw = R"(raw text)";\n'
        '#else\n'
        '#ifndef __STDC__\n#error missing_c_predefines\n#endif\n'
        '#ifdef __cpp_concepts\n#error cxx_feature_leak\n#endif\n'
        'int text_c = CONTEXT;\n'
        'long version = __STDC_VERSION__;\n'
        '// Adjacent splice\\\nint hidden_adjacent;\n'
        '// Whitespace before the newline\\ \nint visible_in_c_spec;\n'
        '#endif\n',
        encoding='utf-8',
    )
    for directory, name, value in (('c-route', 'selected.c', 41), ('cxx-route', 'selected.C', 67)):
        alias_dir = root / directory
        alias_dir.mkdir()
        (alias_dir / name).symlink_to('../text-source.input')
        (alias_dir / 'context.h').write_text(f'#define CONTEXT {value}\n', encoding='utf-8')
    c_alias = 'c-route/selected.c'
    cxx_alias = 'cxx-route/selected.C'

    def preprocess(*flags, profile):
        result = run(*flags, profile=profile, action='-E')
        assert result.returncode == 0 and not result.stderr, (profile, flags, result)
        return result.stdout

    for profile in ('spec', 'gcc', 'clang'):
        c_text = preprocess(c_alias, profile=profile)
        cxx_text = preprocess(cxx_alias, profile=profile)
        assert 'int text_c = 41;' in c_text and 'long version = 202311L;' in c_text, c_text
        assert 'text_cxx' not in c_text and 'hidden_adjacent' not in c_text, c_text
        assert ('visible_in_c_spec' in c_text) == (profile == 'spec'), (profile, c_text)
        assert 'int text_cxx = 67;' in cxx_text and 'R"(raw text)"' in cxx_text, cxx_text
        assert 'text_c =' not in cxx_text and 'version' not in cxx_text, cxx_text

        for left, right, first, second in (
            (c_alias, cxx_alias, 'int text_c = 41;', 'int text_cxx = 67;'),
            (cxx_alias, c_alias, 'int text_cxx = 67;', 'int text_c = 41;'),
        ):
            combined = preprocess(left, right, profile=profile)
            assert combined.count(first) == combined.count(second) == 1, combined
            assert combined.index(first) < combined.index(second), combined

        # A single lexical path can appear twice with different effective languages.
        for first, second in (('c', 'c++'), ('c++', 'c')):
            combined = preprocess('-x', first, c_alias, '-x', second, c_alias, profile=profile)
            c = 'int text_c = 41;'
            cpp = 'int text_cxx = 41;'
            assert combined.count(c) == combined.count(cpp) == 1, combined
            assert (combined.index(c) < combined.index(cpp)) == (first == 'c'), combined


def main():
    (compiler,) = sys.argv[1:]
    compiler = Path(compiler).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-driver-source-selection-') as temp:
        root = Path(temp)
        env = dict(os.environ, LC_ALL='C', NO_COLOR='1', XDG_CACHE_HOME=str(root / 'cache'))
        env.pop('YCXX_DAEMON', None)
        env.pop('YCXX_ROOT', None)
        common = [compiler, 'cxx', '--no-daemon', '--target=x86_64-pc-linux-gnu', '-ffreestanding', '-nostdinc']

        def run(*args, profile='spec', action='-fsyntax-only'):
            arguments = (action, *args) if action is not None else args
            return subprocess.run([*common, f'-fcompat={profile}', *arguments], cwd=root, env=env,
                                  capture_output=True, text=True, timeout=30)

        cpp = f'#ifndef __cplusplus\n#error {CXX_REQUIRED}\n#endif\nint selected(void) {{ return 6; }}\n'
        for name in ('lower.c', 'upper.C', 'root.h', 'source.o'):
            (root / name).write_text(cpp, encoding='utf-8')
        (root / 'alias_c.c').symlink_to('upper.C')
        (root / 'alias_cpp.C').symlink_to('lower.c')
        (root / 'shared.h').write_text(
            f'#ifdef __cplusplus\n#error {CXX_ONLY}\n#else\n#error {C_ONLY}\n#endif\nint selected(void);\n',
            encoding='utf-8',
        )
        (root / 'ordered.rsp').write_text('-xc++ lower.c -xnone upper.C lower.c\n', encoding='utf-8')
        native = ('#if defined(__cplusplus) || __STDC_VERSION__ != 202311L\n#error expected_c23\n#endif\n'
                  'int adjust(int);\nint adjust(int input) { return (input + 2) * 3; }\n')
        for name in ('native.c', 'native.C'):
            (root / name).write_text(native, encoding='utf-8')
        (root / 'native-jump.c').write_text('int jump(void) {\n  goto done;\ndone:\n  return 4;\n}\n', encoding='utf-8')

        # A direct goto is supported. Jumping into a nested block
        # without any locals remains outside the C subset (#4680).
        (root / 'native-bad.c').write_text('int jump(void) {\n  goto done;\n  { done: return 4; }\n}\n', encoding='utf-8')

        for profile in ('spec', 'gcc', 'clang'):
            expect(run('lower.c', profile=profile), 1, ('lower.c:', CXX_REQUIRED))
            expect(run('upper.C', profile=profile), 0)
            expect(run('-xc++', 'lower.c', '-x', 'c++', 'root.h', profile=profile), 0)
            expect(run('-x', 'c', 'upper.C', profile=profile), 1, ('upper.C:', CXX_REQUIRED))
            expect(run('-xc', 'source.o', profile=profile), 1, ('source.o:', CXX_REQUIRED))
            expect(run('alias_c.c', 'alias_cpp.C', profile=profile), 1, ('alias_c.c:', CXX_REQUIRED))
            expect(run('lower.c', '-std=c2x', profile=profile), 1, ('lower.c:', CXX_REQUIRED))
            expect(run('@ordered.rsp', profile=profile), 1, ('lower.c:', CXX_REQUIRED))
            expect(run('-xc', 'shared.h', '-xc++', 'shared.h', profile=profile), 1,
                   ('shared.h:', C_ONLY), ('shared.h:', CXX_ONLY))
            expect(run('-x', 'c++', 'shared.h', '-x', 'c', 'shared.h', profile=profile), 1,
                   ('shared.h:', CXX_ONLY), ('shared.h:', C_ONLY))
            expect(run('native.c', '-o', 'native.o', profile=profile, action='-c'), 0)
            assert (root / 'native.o').stat().st_size > 0, profile
            (root / 'native.o').unlink()
            expect(run('-xc', 'native.C', profile=profile), 0)
            expect(run('native.C', profile=profile), 1, ('native.C:', 'expected_c23'))
            expect(run('native-jump.c', profile=profile), 0)
            expect(run('-xc++', 'native-jump.c', profile=profile), 0)
            expect(run('native-bad.c', profile=profile), 1, ('native-bad.c:2:8:', 'C goto into another block'))
            expect(run('-xc++', 'native-bad.c', profile=profile), 0)

        expect(run('upper.C', '-std=c23'), 1, ("'-std=c23' matches no c source in this request",))
        expect(run('-x', 'cc', 'upper.C'), 1, ("unsupported source language 'cc'",))
        expect(run('-x'), 1, ("argument to '-x' is missing",))
        expect(run('upper.C', '-std=c23', '-pedantic-errors', profile='gcc'), 0,
               ('upper.C:', 'warning:', CXX_MISMATCH))
        expect(run('upper.C', '-std=c23', '-Werror', profile='gcc'), 1,
               ('upper.C:', 'error:', CXX_MISMATCH))
        for flags in (('-Werror', '-w'), ('-w', '-Werror')):
            expect(run('upper.C', '-std=c23', *flags, profile='gcc'), 0)
        expect(run('upper.C', '-std=c23', '-w', profile='clang'), 1,
               ('upper.C:', 'error:', CXX_MISMATCH))
        expect(run('lower.c', 'upper.C', '-std=c23', '-std=c++26'), 1, ('lower.c:', CXX_REQUIRED))
        expect(run('lower.c', 'upper.C', '-std=c23', '-std=c++26', profile='clang'), 1,
               ('lower.c:', 'error:', "'-std=c++26' does not apply to c source"))

        for flags in (('-Werror', '-w'), ('-w', '-Werror')):
            emitted = root / 'upper.o'
            expect(run('lower.c', 'upper.C', '-std=c23', *flags, profile='gcc', action='-c'), 1,
                   ('lower.c:', CXX_REQUIRED))
            assert emitted.is_file() and emitted.stat().st_size and not (root / 'lower.o').exists(), list(root.iterdir())
            emitted.unlink()
        expect(run('upper.C', 'lower.c', '-std=c23', '-Werror', profile='gcc', action='-c'), 1,
               ('upper.C:', 'error:', CXX_MISMATCH), ('lower.c:', CXX_REQUIRED))
        assert not (root / 'lower.o').exists() and not (root / 'upper.o').exists(), list(root.iterdir())
        text_source_selection(root, run)
        source_output_collisions(root, run)
        normalized_source_paths(root, run)


if __name__ == '__main__':
    main()
