"""Configured primary re-exports follow source and graph edits in an existing daemon (#2892)."""

from pathlib import Path
import re
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from project_configured_module_import import build
from runtime_dir import runtime_root


SOURCES = {
    'main.cpp': '''\
import witness.root;
int (*leaf)() = &api::leaf;
int main() { return answer() + leaf(); }
''',
    'implementation.cpp': '''\
module witness.root;
int answer() { return api::leaf() + extra(); }
''',
    'root.cppm': '''\
export module witness.root;
export import witness.left;
export import witness.right;
import witness.hidden;
export int answer();
''',
    'left.cppm': '''\
export module witness.left;
import witness.leaf;
export import witness.leaf;
''',
    'right.cppm': 'export module witness.right;\nexport import witness.leaf;\n',
    'hidden.cppm': 'export module witness.hidden;\nexport int extra() { return 2; }\n',
    'leaf.cppm': 'export module witness.leaf;\nnamespace api { export int leaf() { return 20; } }\n',
}


def check(ycxx, root, resident, mode):
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    resident_scope = root / mode
    scopes = ((resident_scope, resident), (root / (mode + '-cold'), cold))
    for scope, _ in scopes:
        scope.mkdir()
        sources = ', '.join(f'"{name}"' for name in SOURCES)
        (scope / 'build.ycxx').write_text(f'''\
cpp.executable "app" {{
    sources = [{sources}]
    compat = "{mode}"
}}
''', encoding='utf-8')
        for name, text in SOURCES.items():
            (scope / name).write_text(text, encoding='utf-8')

    def edit(name, text):
        for scope, _ in scopes:
            replace_source(scope, name, text)

    def compare(value=None, diagnostic=None):
        for scope, env in scopes:
            build(ycxx, scope, env, 'app', value, diagnostic)

    try:
        compare(42)
        daemon = daemon_identity(ycxx, resident_scope, resident)
        assert daemon is not None
        edit('main.cpp', 'import witness.root;\nint main() { return extra(); }\n')
        compare(diagnostic="use of undeclared identifier 'extra'")
        edit('main.cpp', SOURCES['main.cpp'])
        edit('leaf.cppm', SOURCES['leaf.cppm'].replace('20', '21'))
        compare(44)
        edit('leaf.cppm', SOURCES['leaf.cppm'].replace('leaf()', 'leaf(int)'))
        compare(diagnostic=('no matching function', 'too few arguments'))
        edit('leaf.cppm', SOURCES['leaf.cppm'])
        edit('right.cppm', SOURCES['right.cppm'].replace('export import', 'import'))
        compare(42)
        edit('left.cppm', SOURCES['left.cppm'].replace('export import witness.leaf;\n', ''))
        compare(diagnostic="'api' is not a namespace or class")
        edit('left.cppm', SOURCES['left.cppm'])
        edit('leaf.cppm', SOURCES['leaf.cppm'].replace('witness.leaf', 'witness.replaced'))
        compare(diagnostic="loading named module 'witness.leaf'")
        edit('right.cppm', SOURCES['right.cppm'])
        edit('leaf.cppm', SOURCES['leaf.cppm'])
        compare(42)
        edit('leaf.cppm', SOURCES['leaf.cppm'].replace('witness.leaf;\n', 'witness.leaf;\nimport witness.root;\n'))
        for scope, env in scopes:
            cycle = run_client(ycxx, scope, env, 'build', 'app')
            diagnostic = r"leaf\.cppm:2:\d+: error: import of 'witness\.root' forms a cyclic interface dependency"
            assert cycle.returncode == 1 and re.search(diagnostic, cycle.stderr), (mode, cycle.stderr)
        edit('leaf.cppm', SOURCES['leaf.cppm'])
        compare(42)

        inline_leaf = '''\
export module witness.leaf;
namespace api {
inline namespace v1 {
export int leaf() { return 20; }
int hidden() { return 7; }
}
}
'''
        edit('leaf.cppm', inline_leaf)
        compare(42)
        edit('main.cpp', 'import witness.root;\n'
                         'int main() { return answer() + api::v1::leaf(); }\n')
        compare(42)
        edit('main.cpp', 'import witness.root;\nusing api::leaf;\n'
                         'int main() { return answer() + leaf(); }\n')
        compare(42)
        edit('main.cpp', 'import witness.root;\n'
                         'namespace api { namespace v1 { int local() { return 2; } } }\n'
                         'int (*imported)() = &api::leaf;\nint (*added)() = &api::local;\n'
                         'int main() { return imported() + added(); }\n')
        compare(22)
        edit('hidden.cppm', SOURCES['hidden.cppm'] +
             'namespace api { inline namespace v1 { export int side() { return 1; } } }\n')
        edit('main.cpp', 'import witness.root;\n'
                         'namespace api { namespace v1 { int local() { return 2; } } }\n'
                         'import witness.hidden;\nint (*added)() = &api::local;\n'
                         'int main() { return api::leaf() + api::side() + added(); }\n')
        compare(23)
        edit('hidden.cppm', SOURCES['hidden.cppm'])
        for expression, diagnostic in (
            ('api::hidden()', "no member named 'hidden' in the namespace"),
            ('v1::leaf()', "'v1' is not a namespace or class"),
        ):
            edit('main.cpp', f'import witness.root;\nint main() {{ return {expression}; }}\n')
            compare(diagnostic=diagnostic)
        edit('main.cpp', 'int before() { return api::leaf(); }\n'
                         'import witness.root;\nint main() { return api::leaf(); }\n')
        compare(diagnostic="'api' is not a namespace or class")
        edit('main.cpp', SOURCES['main.cpp'])
        edit('leaf.cppm', inline_leaf.replace('inline namespace', 'namespace'))
        compare(diagnostic="no member named 'leaf' in the namespace")
        edit('implementation.cpp', 'module witness.root;\n'
                                   'int answer() { return api::v1::leaf() + extra(); }\n')
        edit('main.cpp', 'import witness.root;\n'
                         'int main() { return answer() + api::v1::leaf(); }\n')
        compare(42)
        edit('main.cpp', 'import witness.root;\n'
                         'namespace api { inline namespace v1 { int local() { return 2; } } }\n'
                         'int main() { return api::leaf() + api::local(); }\n')
        compare(diagnostic="namespace 'v1' was first defined without 'inline'")

        edit('leaf.cppm', inline_leaf)
        edit('implementation.cpp', SOURCES['implementation.cpp'])
        conflict = "import reaches incompatible inline definitions of namespace 'api::v1'"
        if mode == 'clang':
            # In Clang mode an earlier local definition and an imported inline definition
            # are distinct. A name resolved before the import still uses the local definition.
            local = 'namespace api { namespace v1 { int local() { return 2; } } }\n'
            early_call = 'int before() { return api::v1::local(); }\n'
            imported = 'import witness.root;\n'
            ambiguous = "reference to 'v1' is ambiguous"
            edit('main.cpp', local + early_call + imported +
                 'int main() { return before() + api::leaf(); }\n')
            compare(22)
            edit('main.cpp', local + imported + 'int main() { return api::local(); }\n')
            compare(diagnostic="no member named 'local' in the namespace")
            edit('main.cpp', local + imported + 'int main() { return api::v1::leaf(); }\n')
            compare(diagnostic=ambiguous)

            hidden = SOURCES['hidden.cppm'] + (
                'namespace api { namespace v1 { export int other() { return 3; } } }\n'
            )
            edit('hidden.cppm', hidden)
            # Make the two namespaces ordinarily visible in the consumer. Keep the primary
            # interface's own ordinary import as a separate test below.
            root_without_hidden = SOURCES['root.cppm'].replace('import witness.hidden;\n', '')
            edit('root.cppm', root_without_hidden)
            edit('implementation.cpp',
                 'module witness.root;\nint answer() { return api::leaf(); }\n')
            other = 'import witness.hidden;\n'
            for imports in (imported + other, other + imported):
                edit('main.cpp', imports + 'using api::leaf;\nint main() { return leaf(); }\n')
                compare(20)
                edit('main.cpp', imports + 'int main() { return api::other(); }\n')
                compare(diagnostic="no member named 'other' in the namespace")
                edit('main.cpp', imports + 'int main() { return api::v1::leaf(); }\n')
                compare(diagnostic=ambiguous)
                edit('main.cpp', imports + 'namespace ver = api::v1;\nint main() { return 0; }\n')
                compare(diagnostic=ambiguous)
                edit('main.cpp', imports + local + 'int main() { return api::local(); }\n')
                compare(diagnostic="no member named 'local' in the namespace")
                edit('main.cpp', imports + local.replace('namespace v1', 'inline namespace v1') +
                     'int main() { return api::local() + api::leaf(); }\n')
                compare(22)

            alias = 'namespace ver = api::v1;\n'
            edit('main.cpp', imported + alias + other +
                 'int main() { return ver::leaf(); }\n')
            compare(20)
            edit('main.cpp', imported + alias + other +
                 'int main() { return ver::other(); }\n')
            compare(diagnostic="no member named 'other' in the namespace")
            edit('main.cpp', other + alias + imported +
                 'int main() { return ver::other(); }\n')
            compare(3)
            edit('main.cpp', other + alias + imported +
                 'int main() { return ver::leaf(); }\n')
            compare(diagnostic="no member named 'leaf' in the namespace")
            nested_directive = (
                'namespace support { int value() { return 3; } }\n'
                'namespace api { inline namespace v1 { inline namespace child {\n'
                'using namespace ::support;\n'
                '} } }\n'
            )
            edit('main.cpp', other + alias + imported + nested_directive +
                 'int main() { return ver::value(); }\n')
            compare(diagnostic="no member named 'value' in the namespace")
            edit('main.cpp', other + alias + imported + nested_directive +
                 'int main() { return api::value(); }\n')
            compare(3)

            directive = 'using namespace api::v1;\n'
            edit('main.cpp', imported + directive + other + 'int main() { return leaf(); }\n')
            compare(20)
            edit('main.cpp', imported + directive + other + 'int main() { return other(); }\n')
            compare(diagnostic="use of undeclared identifier 'other'")
            edit('main.cpp', other + directive + imported + 'int main() { return other(); }\n')
            compare(3)
            edit('main.cpp', other + directive + imported + 'int main() { return leaf(); }\n')
            compare(diagnostic="use of undeclared identifier 'leaf'")
            edit('main.cpp', imported + local + other +
                 'int main() { return api::local(); }\n')
            compare(2)
            edit('main.cpp', other + local + imported +
                 'int main() { return api::local(); }\n')
            compare(diagnostic="no member named 'local' in the namespace")

            local_declaration = 'namespace api { namespace v1 { int local(); } }\n'
            edit('main.cpp', local_declaration + imported +
                 'int api::v1::local() { return 2; }\nint main() { return 0; }\n')
            compare(diagnostic=ambiguous)
            edit('main.cpp', local_declaration + alias + imported +
                 'int ver::local() { return 2; }\nint main() { return ver::local(); }\n')
            compare(2)
            local_inline = (
                'namespace api { inline namespace v1 { int selected(); '
                'int branch_value() { return 9; } } }\n'
            )
            edit('main.cpp', imported + local_inline + alias + other +
                 'int ver::selected() { return branch_value(); }\nint main() { return ver::selected(); }\n')
            compare(9)
            other_branch = 'namespace api { inline namespace v1 { int shadow(); } }\n'
            edit('main.cpp', other + alias + imported + other_branch +
                 'int ver::shadow() { return 2; }\nint main() { return 0; }\n')
            compare(diagnostic=("no matching declaration", "no member named 'shadow' in the namespace"))

            # The source provider sees both branches and exports only its own inline one.
            edit('right.cppm', 'export module witness.right;\nimport witness.leaf;\nimport witness.hidden;\n'
                               'export namespace api { inline namespace v1 { int picked() { return 9; } } }\n')
            edit('main.cpp', 'import witness.right;\nint main() { return api::v1::picked(); }\n')
            compare(9)
            edit('right.cppm', SOURCES['right.cppm'])

            # Re-export both facts through one source interface, then edit the other
            # provider's status and body in the same resident daemon.
            edit('root.cppm', root_without_hidden.replace('export int answer();',
                                                         'export import witness.hidden;\nexport int answer();'))
            edit('main.cpp', imported + 'int main() { return api::leaf(); }\n')
            compare(20)
            edit('main.cpp', imported + 'int main() { return api::v1::other(); }\n')
            compare(diagnostic=ambiguous)
            edit('hidden.cppm', hidden.replace('namespace v1', 'inline namespace v1').replace('return 3', 'return 4'))
            compare(4)
            edit('main.cpp', imported + 'int main() { return api::leaf() + api::other(); }\n')
            compare(24)
            edit('hidden.cppm', hidden)
            compare(diagnostic="no member named 'other' in the namespace")
            edit('root.cppm', SOURCES['root.cppm'])
            edit('main.cpp', imported + 'int main() { return answer(); }\n')
            compare(20)
            edit('main.cpp', imported + 'int main() { return api::other(); }\n')
            compare(diagnostic=("no member named 'other' in the namespace", "'api' is not a namespace or class"))
            edit('implementation.cpp', SOURCES['implementation.cpp'])
        else:
            edit('main.cpp', 'namespace api { namespace v1 {} }\n'
                             'import witness.root;\nint main() { return api::leaf(); }\n')
            compare(diagnostic=conflict)
            edit('main.cpp', SOURCES['main.cpp'])
            edit('hidden.cppm', SOURCES['hidden.cppm'] +
                 'namespace api { namespace v1 { export int conflicting() { return 3; } } }\n')
            compare(diagnostic=conflict)
            root = SOURCES['root.cppm'].replace('import witness.hidden;\n', '')
            edit('root.cppm', root.replace('export module witness.root;\n',
                                         'export module witness.root;\nimport witness.hidden;\n'))
            compare(diagnostic=conflict)
        edit('main.cpp', SOURCES['main.cpp'])
        edit('hidden.cppm', SOURCES['hidden.cppm'])
        edit('root.cppm', SOURCES['root.cppm'])
        compare(42)
        assert daemon_identity(ycxx, resident_scope, resident) == daemon
    finally:
        run_client(ycxx, resident_scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-primary-reexports-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve(), env_for(runtime), mode)


if __name__ == '__main__':
    main()
