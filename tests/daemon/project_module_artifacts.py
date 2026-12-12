"""Exercise disk and generated module inputs from native project targets (#2904)."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_inspection import manifest_location, scope_state
from project_module_graph import index_graph
from runtime_dir import runtime_root


def manifest(mode, ambiguous=False):
    entries = '{name = "configured", file = "first.ycmi"}'
    if ambiguous:
        entries += ', {name = "configured", file = "second.ycmi"}'
    return f'''\
generate "first_object" {{
    tool = "/bin/cp"
    args = [input("archive"), output("archive")]
    inputs = {{ archive = "first.a" }}
    outputs = {{ archive = "provider.a" }}
}}
generate "second_object" {{
    tool = "/bin/cp"
    args = [input("archive"), output("archive")]
    inputs = {{ archive = "second.a" }}
    outputs = {{ archive = "provider.a" }}
}}
generate "second_interface" {{
    tool = "/bin/cp"
    args = [input("interface"), output("interface")]
    inputs = {{ interface = "second.ycmi" }}
    outputs = {{ interface = "provider.ycmi" }}
}}
cpp.library "consumer" {{
    sources = ["consumer.cpp"]
    compat = "{mode}"
}}
cpp.executable "disk" {{
    sources = ["main.cpp"]
    deps = ["consumer"]
    module_files = [{entries}]
    link_inputs = [artifact("first_object", "archive")]
}}
cpp.executable "generated" {{
    sources = ["main.cpp"]
    deps = ["consumer"]
    module_files = [{{name = "configured", file = artifact("second_interface", "interface")}}]
    link_inputs = [artifact("second_object", "archive")]
}}
'''


def check(ycxx, ar, scope, resident, mode):
    scope.mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    (scope / 'consumer.cpp').write_text('''\
import configured;
int use() { return result() + (sizeof(result()) == sizeof(short) ? 0 : 1); }
''', encoding='utf-8')
    (scope / 'main.cpp').write_text('int use(); int main() { return use(); }\n', encoding='utf-8')
    (scope / 'build.ycxx').write_text(manifest(mode), encoding='utf-8')

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, *args)
        if diagnostic:
            assert result.returncode == 1 and diagnostic in result.stderr, (args, result.stderr)
        else:
            assert result.returncode == 0, (args, result.stderr)
        return result

    def build(target, *, exit_code=0, diagnostic=None):
        for env in (resident, cold):
            run(env, 'build', target, diagnostic=diagnostic)
            if diagnostic is None:
                program = scope / '.ycxx' / 'out' / target
                result = subprocess.run([program], cwd=scope, timeout=15)
                assert result.returncode == exit_code, (target, result.returncode, exit_code)

    def inspect(target, path, expression):
        before = scope_state(scope)
        result = json.loads(run(cold, 'show', target, '--format=json').stdout)
        assert scope_state(scope) == before, 'show changed the workspace'
        units, _ = index_graph(result['module_graph'])
        artifacts = [unit for unit in units.values() if unit['scan'] == 'configured_artifact']
        assert len(artifacts) == 1 and path in artifacts[0]['source'], artifacts
        facts = [fact for fact in result['facts'] if fact['kind'] == 'module-provider']
        assert len(facts) == 1, result['facts']
        assert 'resolved' in facts[0]['value'] and path in facts[0]['value'], facts
        definition = result['definition']
        where = manifest_location(definition, definition.index(expression))
        provider = f"build.ycxx:{where['line']}:{where['column']}"
        assert facts[0]['origin'] == f'consumer.cpp:1:1 → {provider}', facts
        assert artifacts[0]['declarations'][0]['location'] == where, artifacts
        return result

    def replace(path, content):
        stage = path.with_suffix('.next')
        stage.write_bytes(content)
        stage.replace(path)

    try:
        for name, result_type, value in (('first', 'short', 41), ('second', 'long', 42)):
            source = scope / 'provider.cppm'
            source.write_text(f'export module configured;\nexport {result_type} result() {{ return {value}; }}\n',
                              encoding='utf-8')
            driver = ('cxx', '-std=c++26', f'-fcompat={mode}')
            run(cold, *driver, '--precompile', source.name, '-o', f'{name}.ycmi')
            run(cold, *driver, '-c', source.name, '-o', f'{name}.o')
            subprocess.run([ar, 'rcs', f'{name}.a', f'{name}.o'], cwd=scope, check=True, timeout=15)
        source.unlink()
        disk = scope / 'first.ycmi'
        generated = scope / 'second.ycmi'
        first, second = disk.read_bytes(), generated.read_bytes()
        assert first != second

        build('disk', exit_code=41)
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        build('generated', exit_code=43)
        build('disk', exit_code=41)
        snapshot = inspect('disk', 'first.ycmi', '"first.ycmi"')
        inspect('generated', 'second_interface/provider.ycmi', 'artifact("second_interface", "interface")')
        plan = scope / 'before.json'
        plan.write_text(json.dumps(snapshot), encoding='utf-8')
        alias = manifest(mode).replace('file = "first.ycmi"}]',
                                       'file = "first.ycmi"}, {name = "unused", file = "first.ycmi"}]', 1)
        (scope / 'build.ycxx').write_text(alias, encoding='utf-8')
        build('disk', exit_code=41)
        compared = json.loads(run(cold, 'show', 'disk', '--against', plan.name, '--format=json').stdout)
        changes = compared['module_changes']['units']
        assert len(changes) == 1 and changes[0]['change'] == 'added', changes
        added = changes[0]['after']
        assert added['source'] == 'first.ycmi' and added['declarations'][0]['name'] == 'unused', added
        (scope / 'build.ycxx').write_text(manifest(mode), encoding='utf-8')
        for target, path, original in (('disk', disk, first), ('generated', generated, second)):
            replace(path, b'invalid bytes')
            build(target, diagnostic='invalid compiled module interface')
            replace(path, original)
            build(target, exit_code=41 if target == 'disk' else 43)
        disk.unlink()
        build('disk', diagnostic='cannot read compiled module interface')
        replace(disk, first)
        (scope / 'build.ycxx').write_text(manifest(mode, ambiguous=True), encoding='utf-8')
        build('disk', diagnostic='ambiguous configured providers')
        for spelling in ('configured:part', 'configured.import', 'configured.while', 'configured.and'):
            invalid = manifest(mode).replace('name = "configured"', f'name = "{spelling}"', 1)
            (scope / 'build.ycxx').write_text(invalid, encoding='utf-8')
            build('disk', diagnostic='expected a primary module name')
        (scope / 'build.ycxx').write_text(manifest(mode), encoding='utf-8')
        build('disk', exit_code=41)
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-project-module-artifact-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, sys.argv[2], root / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
