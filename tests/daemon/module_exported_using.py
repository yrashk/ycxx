"""Check source imports of ordinary functions named by exported using-declarations."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


DECLARATIONS = '''\
namespace origin { int measure(int); int measure(long); }
namespace versioned { inline namespace v { int measure(int); } }
namespace versioned { inline namespace w { int measure(int); } }
int beside(int);
'''
TEXTUAL = '''\
#include "original.hpp"
int origin::measure(int n) { return n + 1; }
int origin::measure(long n) { return n + 2; }
int beside(int n) { return n; }
using Position = int (*)(int);
extern "C" Position original() { return &origin::measure; }
'''
FIRST_BINDING = '''\
module;
#include "original.hpp"
export module ordinary_using;
export namespace api { using origin::measure; }
export using ::beside;
namespace versioned { export using v::measure; }
'''
SECOND_BINDING = 'namespace mirror { export using origin::measure; }\n'
IMPORT = 'import ordinary_using;\n'
CONSUMER = IMPORT + '''\
using Position = int (*)(int);
extern "C" Position original();
int beside(int);
int main() {
  Position a = api::measure;
  Position b = mirror::measure;
  return a != b || a != original() || a(41) != 42 || api::measure(40L) != 42 || beside(42) != 42;
}
'''


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    for name, source in (('original.hpp', DECLARATIONS), ('ordinary.cpp', TEXTUAL),
                         ('provider.cppm', FIRST_BINDING + SECOND_BINDING), ('consumer.cpp', CONSUMER)):
        (scope / name).write_text(source, encoding='utf-8')

    def compare(diagnostic=None, extra_sources=()):
        results = []
        for env in (resident, cold):
            result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}',
                                'provider.cppm', 'consumer.cpp', 'ordinary.cpp', *extra_sources, '-o', 'program')
            assert result.returncode == (diagnostic is not None), (mode, result.stderr)
            if diagnostic is not None:
                assert diagnostic in result.stderr, (mode, result.stderr)
            else:
                program = subprocess.run([scope / 'program'], cwd=scope, timeout=15)
                assert program.returncode == 0, (mode, program.returncode)
            results.append((result.returncode, result.stderr))
        assert results[0] == results[1], (mode, results)

    try:
        compare()
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None

        replace_source(scope, 'provider.cppm', FIRST_BINDING)
        compare("'mirror' is not a namespace or class")
        replace_source(scope, 'provider.cppm', FIRST_BINDING + SECOND_BINDING)
        compare()

        replace_source(scope, 'consumer.cpp', IMPORT + 'int result() { return origin::measure(41); }\nint main() {}\n')
        compare("'origin' is not a namespace or class")
        replace_source(scope, 'consumer.cpp', IMPORT + 'namespace mirror { int measure; }\nint main() {}\n')
        compare("conflicting declaration of 'measure'")
        replace_source(scope, 'consumer.cpp', IMPORT + 'int mirror::measure(int n) { return n; }\nint main() {}\n')
        compare("no member named 'measure'")
        same_signature = 'namespace mirror { int measure(int); }\n'
        call = 'int main() { return mirror::measure(41); }\n'
        replace_source(scope, 'consumer.cpp', IMPORT + same_signature + 'int main() {}\n')
        compare(None if mode == 'gcc' else "conflicting declaration of 'measure'")
        if mode == 'gcc':
            replace_source(scope, 'consumer.cpp', IMPORT + same_signature + call)
            compare('ambiguous')
        replace_source(scope, 'consumer.cpp', same_signature + IMPORT + 'int main() {}\n')
        compare()
        replace_source(scope, 'consumer.cpp', same_signature + IMPORT + call)
        compare('ambiguous')
        for definition in ('namespace mirror { int measure(int n) { return n; } }\n',
                           'int mirror::measure(int n) { return n; }\n'):
            replace_source(scope, 'consumer.cpp', same_signature + IMPORT + definition + 'int main() {}\n')
            compare("conflicting declaration of 'measure'" if mode == 'spec' else None)
        replace_source(scope, 'consumer.cpp', IMPORT + 'namespace mirror { int measure(double) { return 0; } }\n'
                       'int main() { return mirror::measure(41.0); }\n')
        compare()
        replace_source(scope, 'consumer.cpp', IMPORT + 'int versioned::measure(int n) { return n; }\n'
                       'int main() { return versioned::measure(42) != 42; }\n')
        compare("no member named 'measure'" if mode == 'gcc' else None)
        (scope / 'exact.cpp').write_text('namespace versioned { int measure(int); }\n'
                                        'int exact() { return versioned::measure(42); }\n', encoding='utf-8')
        replace_source(scope, 'ordinary.cpp', TEXTUAL + 'int versioned::v::measure(int n) { return n + 1; }\n')
        replace_source(scope, 'consumer.cpp', 'namespace versioned { int measure(int); }\n' + IMPORT +
                       'int versioned::measure(int n) { return n; }\nint exact();\n'
                       'int main() { return exact() != 42; }\n')
        compare('ambiguous' if mode == 'spec' else None, ('exact.cpp',))
        (scope / 'second.cppm').write_text('module;\n#include "original.hpp"\nexport module second_using;\n'
                                          'namespace versioned { export using w::measure; }\n', encoding='utf-8')
        (scope / 'exact-origin.hpp').write_text('namespace versioned { int measure(int); }\n', encoding='utf-8')
        (scope / 'exact-provider.cppm').write_text('module;\n#include "exact-origin.hpp"\nexport module exact_using;\n'
                                                  'namespace versioned { export using ::versioned::measure; }\n',
                                                  encoding='utf-8')
        exact_definition = ('import exact_using;\nint versioned::measure(int n) { return n; }\nint exact();\n'
                            'int main() { return exact() != 42; }\n')
        sources = ('second.cppm', 'exact-provider.cppm', 'exact.cpp')
        replace_source(scope, 'consumer.cpp', exact_definition)
        compare("no member named 'measure'" if mode == 'gcc' else None, sources)
        replace_source(scope, 'consumer.cpp', IMPORT + 'import second_using;\n' + exact_definition)
        diagnoses = {'gcc': "no member named 'measure'", 'spec': 'ambiguous'}
        compare(diagnoses.get(mode), sources)
        (scope / 'other.cppm').write_text('module;\n#include "original.hpp"\nexport module other_using;\n'
                                         'namespace versioned { export using ::origin::measure; }\n',
                                         encoding='utf-8')
        replace_source(scope, 'consumer.cpp', 'import other_using;\n' + exact_definition)
        compare({'gcc': "no member named 'measure'", 'spec': "conflicting declaration of 'measure'"}.get(mode),
                ('other.cppm', 'exact-provider.cppm', 'exact.cpp'))
        replace_source(scope, 'consumer.cpp', IMPORT + 'import second_using;\n' +
                       exact_definition.removeprefix('import exact_using;\n'))
        compare("no member named 'measure'" if mode == 'gcc' else 'ambiguous', sources)
        replace_source(scope, 'ordinary.cpp', TEXTUAL)
        replace_source(scope, 'consumer.cpp', CONSUMER)
        compare()

        (scope / 'implementation.cpp').write_text(
            'module ordinary_using;\n'
            'extern "C" int via_implementation() { return mirror::measure(41); }\n',
            encoding='utf-8')
        replace_source(scope, 'consumer.cpp', IMPORT + 'extern "C" int via_implementation();\n'
                       'int main() { return via_implementation() != 42; }\n')
        compare(extra_sources=('implementation.cpp',))

        (scope / 'forwarded.cppm').write_text('export module forwarded_using;\nexport import ordinary_using;\n',
                                             encoding='utf-8')
        replace_source(scope, 'consumer.cpp', CONSUMER.replace(IMPORT, 'import forwarded_using;\n', 1))
        compare(extra_sources=('forwarded.cppm',))

        (scope / 'inline-forward.cppm').write_text('export module inline_forward;\nimport ordinary_using;\n'
                                                   'namespace versioned { export using ::versioned::measure; }\n',
                                                   encoding='utf-8')
        (scope / 'inline-origin.cpp').write_text('#include "original.hpp"\n'
                                                 'int exact_inline() { return versioned::v::measure(42); }\n',
                                                 encoding='utf-8')
        inline_sources = ('inline-forward.cppm', 'inline-origin.cpp')
        inline_declarations = DECLARATIONS.replace('namespace versioned { inline namespace w { int measure(int); } }\n', '')
        replace_source(scope, 'original.hpp', inline_declarations)
        replace_source(scope, 'consumer.cpp', 'import inline_forward;\nint versioned::measure(int n) { return n; }\n'
                       'int exact_inline();\nint main() { return exact_inline() != 42; }\n')
        forwarded_diagnostic = "no member named 'measure'" if mode == 'gcc' else None
        compare(forwarded_diagnostic, inline_sources)
        replace_source(scope, 'original.hpp', inline_declarations.replace('inline namespace v', 'namespace v'))
        compare("no member named 'measure'", inline_sources)
        replace_source(scope, 'original.hpp', inline_declarations)
        compare(forwarded_diagnostic, inline_sources)
        replace_source(scope, 'original.hpp', DECLARATIONS)

        (scope / 'hidden-bridge.cppm').write_text('export module hidden_using;\nimport ordinary_using;\n'
                                                 'export int run();\n', encoding='utf-8')
        (scope / 'hidden-implementation.cpp').write_text(
            'module hidden_using;\nusing Position = int (*)(int);\n'
            'int run() { Position a = api::measure; Position b = mirror::measure;\n'
            '  return a == b ? a(41) : 0; }\n', encoding='utf-8')
        hidden_sources = ('hidden-bridge.cppm', 'hidden-implementation.cpp')
        replace_source(scope, 'consumer.cpp', 'import hidden_using;\nint main() { return run() != 42; }\n')
        compare(extra_sources=hidden_sources)
        replace_source(scope, 'consumer.cpp', 'import hidden_using;\nint main() { return mirror::measure(41); }\n')
        compare("'mirror' is not a namespace or class", hidden_sources)

        # The version 1 artifact would reconstruct a different function identity for this binding.
        result = run_client(ycxx, scope, resident, 'cxx', '-std=c++26', f'-fcompat={mode}',
                            '--precompile', 'provider.cppm', '-o', 'provider.ycmi')
        assert result.returncode == 1 and 'supported exports' in result.stderr, (mode, result.stderr)
        assert not (scope / 'provider.ycmi').exists(), mode
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-using-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve() / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
