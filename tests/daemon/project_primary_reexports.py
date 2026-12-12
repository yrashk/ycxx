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
            diagnostic = (r"leaf\.cppm:2:\d+: error: (?:loading named module 'witness\.root'|"
                          r"import of 'witness\.root' forms a cyclic interface dependency)")
            assert cycle.returncode == 1 and re.search(diagnostic, cycle.stderr), (mode, cycle.stderr)
        edit('leaf.cppm', SOURCES['leaf.cppm'])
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
