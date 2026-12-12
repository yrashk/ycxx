"""Load an ordinary dependency of a source-free compiled interface (#3874)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from runtime_dir import runtime_root


FACADE = '''\
export module ordinary_facade;
import ordinary_leaf;
export int call_leaf() { return adjust(40); }
'''


def check(ycxx, ar, scope, resident, mode):
    scope.mkdir()
    cold = {name: value for name, value in resident.items() if name != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    leaf = scope / 'ordinary_leaf.ycmi'
    leaf_mapping = f'-fmodule-file=ordinary_leaf={leaf.name}'
    facade = scope / 'ordinary_facade.ycmi'
    facade_mapping = f'-fmodule-file=ordinary_facade={facade.name}'
    relay_mapping = '-fmodule-file=ordinary_relay=ordinary_relay.ycmi'
    (scope / 'main.cpp').write_text('import ordinary_facade;\nint main() { return call_leaf(); }\n', encoding='utf-8')
    (scope / 'hidden.cpp').write_text('import ordinary_facade;\nint use() { return adjust(40); }\n', encoding='utf-8')
    (scope / 'direct.cpp').write_text('import ordinary_facade;\nimport ordinary_leaf;\n'
                                      'int use() { return adjust(40); }\n', encoding='utf-8')
    (scope / 'relay.cpp').write_text('import ordinary_relay;\nint use() { return relay(); }\n', encoding='utf-8')
    (scope / 'build.ycxx').write_text(f'''\
generate "objects" {{
    tool = "/bin/cp"
    args = [input("archive"), output("archive")]
    inputs = {{ archive = "module-objects.a" }}
    outputs = {{ archive = "providers.a" }}
}}
generate "leaf_artifact" {{
    tool = "/bin/cp"
    args = [input("interface"), output("interface")]
    inputs = {{ interface = "ordinary_leaf.ycmi" }}
    outputs = {{ interface = "ordinary_leaf.ycmi" }}
}}
cpp.executable "program" {{
    sources = ["main.cpp"]
    compat = "{mode}"
    module_files = [{{name = "ordinary_facade", file = "ordinary_facade.ycmi"}},
                    {{name = "ordinary_leaf", file = "ordinary_leaf.ycmi"}}]
    link_inputs = [artifact("objects", "archive")]
}}
cpp.executable "generated" {{
    sources = ["main.cpp"]
    compat = "{mode}"
    module_files = [{{name = "ordinary_facade", file = "ordinary_facade.ycmi"}},
                    {{name = "ordinary_leaf", file = artifact("leaf_artifact", "interface")}}]
    link_inputs = [artifact("objects", "archive")]
}}
''', encoding='utf-8')

    def check_result(program, expected):
        result = subprocess.run([program], cwd=scope, timeout=15)
        assert result.returncode == expected, (mode, program, result.returncode, expected)

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if diagnostic is None:
            assert result.returncode == 0, (args, result.stderr)
        else:
            assert result.returncode == 1 and diagnostic in result.stderr, (args, result.stderr)

    def produce(name, source, *dependencies):
        path = scope / f'{name}.cppm'
        path.write_text(source, encoding='utf-8')
        run(cold, *dependencies, '--precompile', path.name, '-o', f'{name}.ycmi')
        run(cold, *dependencies, '-c', path.name, '-o', f'{name}.o')
        path.unlink()

    def produce_leaf(type_, added):
        produce('ordinary_leaf', 'export module ordinary_leaf;\n'
                f'export {type_} adjust({type_} value) {{ return value + {added}; }}\n')

    def check_syntax(env, path='main.cpp', diagnostic=None, options=()):
        run(env, facade_mapping, *options, '-fsyntax-only', path, diagnostic=diagnostic)

    def check_runtime(env, expected):
        run(env, facade_mapping, leaf_mapping, 'main.cpp', 'ordinary_facade.o', 'ordinary_leaf.o', '-o', 'program')
        check_result(scope / 'program', expected)

    def archive_objects():
        temporary = scope / 'temporary.a'
        subprocess.run([ar, 'rcs', temporary, 'ordinary_facade.o', 'ordinary_leaf.o'],
                       cwd=scope, check=True, timeout=15)
        temporary.replace(scope / 'module-objects.a')

    def check_project(env, expected=None, diagnostic=None, target='program'):
        result = run_client(ycxx, scope, env, 'build', target)
        if diagnostic is None:
            assert result.returncode == 0, (mode, target, result.stderr)
            check_result(scope / '.ycxx' / 'out' / target, expected)
        else:
            assert result.returncode == 1 and diagnostic in result.stderr, (mode, target, result.stderr)

    try:
        produce_leaf('int', 1)
        produce('ordinary_facade', FACADE, leaf_mapping)
        produce('ordinary_relay', 'export module ordinary_relay;\nimport ordinary_facade;\n'
                'export int relay() { return call_leaf(); }\n', facade_mapping, leaf_mapping)
        archive_objects()
        baseline = facade.read_bytes()
        for env in (resident, cold):
            check_runtime(env, 41)
            check_project(env, 41)
            check_project(env, 41, target='generated')
            check_syntax(env, 'hidden.cpp', "use of undeclared identifier 'adjust'", (leaf_mapping,))
            check_syntax(env, 'direct.cpp', options=(leaf_mapping,))
            check_syntax(env, diagnostic="no configured compiled module dependency 'ordinary_leaf'")
            run(env, relay_mapping, facade_mapping, leaf_mapping, '-fsyntax-only', 'relay.cpp')
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        duplicate = leaf.with_suffix('.other.ycmi')
        duplicate.write_bytes(leaf.read_bytes())
        for env in (resident, cold):
            check_syntax(env, diagnostic="ambiguous configured providers for module 'ordinary_leaf'",
                         options=(leaf_mapping, f'-fmodule-file=ordinary_leaf={duplicate.name}'))
        duplicate.unlink()

        produce_leaf('int', 2)
        archive_objects()
        for env in (resident, cold):
            check_runtime(env, 42)
            check_project(env, 42)
            check_project(env, 42, target='generated')
        assert facade.read_bytes() == baseline

        produce_leaf('long', 3)
        archive_objects()
        for env in (resident, cold):
            diagnostic = None if mode == 'clang' else 'different declaration fingerprint'
            check_syntax(env, diagnostic=diagnostic, options=(leaf_mapping,))
            run(env, relay_mapping, facade_mapping, leaf_mapping, '-fsyntax-only', 'relay.cpp', diagnostic=diagnostic)
            if diagnostic:
                check_project(env, diagnostic=diagnostic)
                check_project(env, diagnostic=diagnostic, target='generated')
            else:
                result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', '-fcompat=clang', facade_mapping,
                                    leaf_mapping, 'main.cpp', 'ordinary_facade.o', 'ordinary_leaf.o', '-o', 'stale')
                assert result.returncode == 1, result.stderr
                assert 'adjust' in result.stderr or 'compiled module interface mismatch' in result.stderr, result.stderr
        assert facade.read_bytes() == baseline

        produce('ordinary_facade', FACADE, leaf_mapping)
        archive_objects()
        for env in (resident, cold):
            check_runtime(env, 43)
            check_project(env, 43)
            check_project(env, 43, target='generated')
        moved = leaf.with_suffix('.moved')
        leaf.replace(moved)
        for env in (resident, cold):
            check_syntax(env, diagnostic='cannot read compiled module interface', options=(leaf_mapping,))
            check_project(env, diagnostic='cannot read compiled module interface')
        moved.replace(leaf)
        for env in (resident, cold):
            check_runtime(env, 43)
            check_project(env, 43)
        valid = facade.read_bytes()
        truncated = facade.with_suffix('.truncated')
        truncated.write_bytes(valid[:-1])
        truncated.replace(facade)
        for env in (resident, cold):
            check_syntax(env, diagnostic='invalid compiled module interface', options=(leaf_mapping,))
        restored = facade.with_suffix('.restored')
        restored.write_bytes(valid)
        restored.replace(facade)
        run(resident, facade_mapping, leaf_mapping, '-c', '-MD', 'main.cpp', '-o', 'consumer.o')
        dependencies = (scope / 'consumer.d').read_text(encoding='utf-8')
        assert leaf.name in dependencies and facade.name in dependencies, dependencies
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-dependency-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, sys.argv[2], root / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
