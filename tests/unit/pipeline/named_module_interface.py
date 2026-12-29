"""Check the first native named-module slice and its Itanium object symbols."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from string_builtin_symbols import elf_symbols, macho_symbols


INTERFACE = """\
module;
#include "global.h"
#include "concepts.h"
#include "operators.h"
export module sample.core;
export {}
export ;
export using library::Complete;
export namespace operator_api { using operators::operator+, operators::operator==; }
static_assert(Complete<int>);
int helper() { return 4; }
export {
  const int base = 9;
  int value() { return base + helper() + global_value(); }
}
namespace demo {
  export int twice(int x) { return x + x; }
  int local();
  static int hidden();
}
int demo::local() { return 8; }
int demo::hidden() { return 6; }
static int outer_hidden(int n) { return n + 1; }
export int local_control() { return outer_hidden(demo::hidden()); }
extern "C++" int global_api::value() { return 17; }
extern "C" int global_api::c_linked() { return 18; }
extern "C++" int global_value() { return 29; }
export extern "C" int bridge() { return value(); }
export extern "C++" int published();
extern "C++" int published();
export extern "C++" int published() { return 19; }
"""

TEXTUAL = """\
static int outer_hidden(int n) {
  static volatile int counter = 1;
  struct Local {
    int call(int value) { return value + 2; }
  };
  Local local;
  return local.call(n) + counter;
}
namespace text {
  static int hidden();
}
int text::hidden() { return 6; }
int local_control() { return outer_hidden(text::hidden()); }
"""

PARTITION = """\
module sample.core:one.two;
const int base = 9;
int value() { return base; }
"""

EXPORT_AFTER_UNEXPORTED = (
    'export extern "C++" int global_value() { return 29; }',
    'export extern "C++" int global_api::value() { return 29; }',
)

INVALID = (
    ("int before;\nexport module invalid;\n", "module declaration must start"),
    ("export module invalid;\nexport module repeated;\n", "only one module declaration"),
    ("export module invalid;\nexport static int hidden;\n", "internal linkage"),
    ("export module invalid;\nstatic int hidden();\nexport int hidden() { return 1; }\n", "internal linkage"),
    ("export module invalid;\nstatic int hidden;\nexport extern int hidden;\n", "internal linkage"),
    ("export module invalid;\nnamespace api { static int hidden(); }\nexport int api::hidden() { return 1; }\n",
     "internal linkage"),
    ("export module invalid;\nint value();\nexport int value();\n", "after a declaration with module linkage"),
    ("export module invalid;\nnamespace api { int hidden(); }\nexport int api::hidden() { return 1; }\n",
     "after a declaration with module linkage"),
    ('module;\n#include "global.h"\nexport module invalid;\nint global_api::value() { return 1; }\n',
     "different module attachment"),
    ('module;\n#include "global.h"\nexport module invalid;\nnamespace global_api { int value() { return 1; } }\n',
     "different module attachment"),
    ('module;\n#include "global.h"\nexport module invalid;\nint global_api::c_linked() { return 1; }\n',
     "different module attachment"),
    ('module;\n#include "global.h"\nexport module invalid;\nnamespace global_api { int c_linked() { return 1; } }\n',
     "different module attachment"),
    ('module;\n#include "global.h"\nexport module invalid;\nint global_api::internal() { return 1; }\n',
     "different module attachment"),
    ('module;\n#include "global.h"\nexport module invalid;\nnamespace global_api { int internal() { return 1; } }\n',
     "different module attachment"),
    ("export module invalid;\nnamespace api { int hidden(); }\nexport using api::hidden;\n",
     "names 'hidden' without external linkage"),
    ('module;\n#include "concepts.h"\nexport module invalid;\nexport using library::Hidden;\n',
     "names 'Hidden' without external linkage"),
    ("export module invalid;\nexport namespace N { export int value(); }\n", "in another export declaration"),
    ("export module invalid;\nint value();\nimport other;\n", "a module import must appear"),
    ("export module invalid;\nimport invalid;\n", "cannot import its own primary interface"),
    ("module example;\n", "requires loading the primary interface"),
    ("import other;\n", "loading named module 'other' is not supported"),
)


def main():
    ycxx = Path(sys.argv[1]).resolve()
    env = {key: value for key, value in os.environ.items() if key not in ("YCXX_DAEMON", "YCXX_ROOT")}
    env.update(LC_ALL="C", YCXX_NO_DAEMON="1", YCXX_THREADS="1")
    with tempfile.TemporaryDirectory(prefix="ycxx-named-module-") as temporary:
        work = Path(temporary)
        (work / "global.h").write_text(
            'extern "C++" int global_value();\n'
            'namespace global_api { int value(); extern "C" int c_linked(); static int internal(); }\n'
        )
        (work / "concepts.h").write_text(
            'namespace library {\n'
            'template<class T> concept Complete = requires { sizeof(T); };\n'
            'namespace { template<class T> concept Hidden = true; }\n'
            '}\n'
        )
        (work / "operators.h").write_text(
            'namespace operators {\n'
            'struct Number { int value; };\n'
            'inline int operator+(Number a, Number b) { return a.value + b.value; }\n'
            'inline bool operator==(Number a, Number b) { return a.value == b.value; }\n'
            '}\n'
            'void* operator new(decltype(sizeof(0)), int*) noexcept;\n'
        )
        (work / "typename_operator.cppm").write_text(
            'module;\n#include "operators.h"\nexport module typename_operator;\n'
            'export namespace operator_api { using typename operators::operator+; }\n'
        )
        (work / "typename_global_operator.cppm").write_text(
            'module;\n#include "operators.h"\nexport module typename_global_operator;\n'
            'export using typename ::operator new;\n'
        )
        (work / "interface.cppm").write_text(INTERFACE)
        (work / "partition.cppm").write_text(PARTITION)
        (work / "textual.cpp").write_text(TEXTUAL)
        (work / "provider.cppm").write_text(
            'export module sample.source;\n'
            'export int measure(int n);\n'
            'int measure(int n) { return n + 1; }\n'
            'export int from_implementation();\n'
            'namespace detail { int adjust(int n) { return n + 8; } }\n'
            'static int private_to_file() { return 3; }\n'
        )
        (work / "importer.cpp").write_text('import sample.source;\nint main() { return measure(41) - 42; }\n')
        (work / "implementation.cpp").write_text(
            'module sample.source;\nint from_implementation() { return detail::adjust(34); }\n'
        )
        (work / "forward.cppm").write_text('export module sample.forward;\nexport import sample.source;\n')
        (work / "forward_consumer.cpp").write_text('import sample.forward;\nint measured() { return measure(41); }\n')
        object_path = work / "module.o"

        def compile_(source, target, mode):
            return subprocess.run([ycxx, "cxx", "-std=c++26", f"--target={target}", f"-fcompat={mode}",
                                   "-c", source, "-o", object_path], env=env, cwd=work,
                                  capture_output=True, text=True, timeout=60)

        targets = (
            ("x86_64-pc-linux-gnu", "", elf_symbols),
            ("aarch64-unknown-linux-gnu", "", elf_symbols),
            ("arm64-apple-darwin", "_", macho_symbols),
        )
        for target, prefix, read_symbols in targets:
            for mode in ("spec", "gcc", "clang"):
                for source, names in (
                    ("interface.cppm", {"_ZGIW6sampleW4core", "_ZW6sampleW4core4base",
                                        "_ZW6sampleW4core5valuev", "_ZW6sampleW4core6helperv",
                                        "_ZN4demoW6sampleW4core5twiceEi", "_ZN4demoW6sampleW4core5localEv",
                                        "_ZN4demoL6hiddenEv", "_ZL12outer_hiddeni",
                                        "_ZN10global_api5valueEv", "_Z12global_valuev",
                                        "_Z9publishedv", "bridge", "c_linked"}),
                    ("partition.cppm", {"_ZGIW6sampleW4coreWP3oneW3two", "_ZW6sampleW4core4base",
                                        "_ZW6sampleW4core5valuev"}),
                    ("textual.cpp", {"_ZN4textL6hiddenEv", "_ZL12outer_hiddeni", "_Z13local_controlv",
                                     "_ZZL12outer_hiddeniE7counter", "_ZZL12outer_hiddeniEN5Local4callEi"}),
                ):
                    result = compile_(source, target, mode)
                    assert result.returncode == 0, (source, target, mode, result.stderr)
                    definitions = {name for name, defined in read_symbols(object_path.read_bytes()) if defined}
                    expected = {prefix + name for name in names}
                    assert expected <= definitions, (source, target, mode, sorted(expected - definitions))

                imported = subprocess.run([ycxx, "cxx", "-std=c++26", f"--target={target}", f"-fcompat={mode}",
                                           "-c", "provider.cppm", "importer.cpp"], env=env, cwd=work,
                                          capture_output=True, text=True, timeout=60)
                assert imported.returncode == 0, (target, mode, imported.stderr)
                consumer = dict(read_symbols((work / "importer.o").read_bytes()))
                provider = dict(read_symbols((work / "provider.o").read_bytes()))
                for name in ("_ZGIW6sampleW6source", "_ZW6sampleW6source7measurei"):
                    assert consumer.get(prefix + name) is False, (target, mode, consumer)
                    assert provider.get(prefix + name) is True, (target, mode, provider)
                (work / "implementation.o").unlink(missing_ok=True)
                implemented = subprocess.run([ycxx, "cxx", "-std=c++26", f"--target={target}", f"-fcompat={mode}",
                                              "-c", "provider.cppm", "implementation.cpp"], env=env, cwd=work,
                                             capture_output=True, text=True, timeout=60)
                assert implemented.returncode == 0, (target, mode, implemented.stderr)
                implementation = dict(read_symbols((work / "implementation.o").read_bytes()))
                assert implementation.get(prefix + "_ZGIW6sampleW6source") is False, implementation
                assert implementation.get(prefix + "_ZN6detailW6sampleW6source6adjustEi") is False, implementation
                assert implementation.get(prefix + "_ZW6sampleW6source19from_implementationv") is True, implementation
                (work / "forward.o").unlink(missing_ok=True)
                (work / "forward_consumer.o").unlink(missing_ok=True)
                forwarded = subprocess.run([ycxx, "cxx", "-std=c++26", f"--target={target}", f"-fcompat={mode}",
                                            "-c", "provider.cppm", "forward.cppm", "forward_consumer.cpp"],
                                           env=env, cwd=work, capture_output=True, text=True, timeout=60)
                assert forwarded.returncode == 0, (target, mode, forwarded.stderr)
                forward = dict(read_symbols((work / "forward.o").read_bytes()))
                downstream = dict(read_symbols((work / "forward_consumer.o").read_bytes()))
                assert forward.get(prefix + "_ZGIW6sampleW7forward") is True, forward
                assert forward.get(prefix + "_ZGIW6sampleW6source") is False, forward
                assert downstream.get(prefix + "_ZGIW6sampleW7forward") is False, downstream
                assert downstream.get(prefix + "_ZW6sampleW6source7measurei") is False, downstream

        for mode in ("spec", "gcc", "clang"):
            for source, rejected in (("typename_operator.cppm", ("clang",)),
                                     ("typename_global_operator.cppm", ("gcc", "clang"))):
                named_operator = compile_(source, targets[0][0], mode)
                assert named_operator.returncode == int(mode in rejected), (source, mode, named_operator.stderr)
                if mode in rejected:
                    assert "unexpected 'operator'" in named_operator.stderr, (source, mode, named_operator.stderr)
            for declaration, body, diagnostic in (
                ('module sample.source;', 'int use() { return private_to_file(); }',
                 "use of undeclared identifier 'private_to_file'"),
                ('module sample.source:part;', 'int use() { return measure(2); }',
                 "use of undeclared identifier 'measure'"),
                ('import sample.source;', 'int use() { return detail::adjust(2); }',
                 "'detail' is not a namespace or class"),
                ('module sample.source;', 'import sample.source;', 'cannot import its own primary interface'),
                ('module sample.source;', 'int measure(int) { return 0; }', 'redefinition'),
                ('module sample.source;', 'int measure(int);\nint measure(int) { return 0; }', 'redefinition'),
                ('module sample.source;', 'namespace detail { int adjust(int) { return 0; } }', 'redefinition'),
                ('module sample.source;', 'namespace detail { int adjust(int); }\nint detail::adjust(int) { return 0; }',
                 'redefinition'),
            ):
                (work / "unchecked.cpp").write_text(f'{declaration}\n{body}\n')
                checked = subprocess.run([ycxx, "cxx", "-std=c++26", f"-fcompat={mode}", "-fsyntax-only",
                                          "provider.cppm", "unchecked.cpp"], env=env, cwd=work,
                                         capture_output=True, text=True, timeout=60)
                assert checked.returncode == 1 and diagnostic in checked.stderr, (mode, body, checked.stderr)
            for code, diagnostic in INVALID:
                (work / "invalid.cppm").write_text(code)
                result = compile_("invalid.cppm", targets[0][0], mode)
                assert result.returncode == 1 and diagnostic in result.stderr, (mode, code, result.stderr)
            for declaration in EXPORT_AFTER_UNEXPORTED:
                (work / "export_again.cppm").write_text(
                    'module;\n#include "global.h"\nexport module export_again;\n' + declaration + '\n'
                )
                result = compile_("export_again.cppm", targets[0][0], mode)
                if mode == "spec":
                    assert result.returncode == 1 and "after a non-exported declaration" in result.stderr, (
                        mode, declaration, result.stderr
                    )
                else:
                    assert result.returncode == 0, (mode, declaration, result.stderr)


if __name__ == "__main__":
    main()
