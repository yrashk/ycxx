"""Build a host tool and selected target with distinct providers of the same module."""

import json
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client, traced_build
from project_native_host_witness import prepare as prepare_witness
from project_staged_witness import check_observation_reuse, score_value
from project_targets import AARCH64_LINUX, DARWIN, LINUX, executable, namespace
from runtime_dir import runtime_root


SCAN = r'''\
"$1"
score=$?
printf '#define SCANNED_SCORE %s\n' "$score" > "$2"
'''


def copy_producer(generator, name, extension):
    return f'''\
generate "{generator}" {{
    tool = "/bin/cp"
    args = [input("file"), output("file")]
    inputs = {{ file = "{name}.{extension}" }}
    outputs = {{ file = "provider.{extension}" }}
}}
'''


def manifest(mode, *, host_disk=False):
    host_interface = 'artifact("host_interface", "file")'
    target_interface = 'artifact("target_interface", "file")'
    host_archive = 'artifact("host_object", "file")'
    target_archive = 'artifact("target_object", "file")'
    interface = target_interface if host_disk else f'{{ host = {host_interface}, target = {target_interface} }}'
    archive = target_archive if host_disk else f'{{ host = {host_archive}, target = {target_archive} }}'
    host_config = f'''\
    sources = ["scanner.cpp", "consumer.cpp"]
    module_files = [{{ name = "configured", file = "host.ycmi" }}]
    link_inputs = [{host_archive}]
''' if host_disk else '    sources = ["scanner.cpp"]\n    deps = ["shared"]\n'
    definition = ''.join(copy_producer(generator, name, extension) for generator, name, extension in (
        ('host_interface', 'host', 'ycmi'), ('host_object', 'host', 'a'),
        ('target_interface', 'target', 'ycmi'), ('target_object', 'target', 'a'),
    ) if not (host_disk and generator == 'host_interface'))
    return definition + f'''\
cpp.library "shared" {{
    sources = ["consumer.cpp"]
    compat = "{mode}"
    module_files = [{{ name = "configured", file = {interface} }}]
    public_link_inputs = [{archive}]
}}
cpp.host_executable "scanner" {{
    compat = "{mode}"
{host_config}}}
generate "scan" {{
    tool = "/bin/sh"
    args = ["-c", {json.dumps(SCAN)}, "scan", input("scanner"), output("header")]
    inputs = {{ scanner = artifact("scanner", "executable") }}
    outputs = {{ header = "scan.hh" }}
}}
cpp.executable "app" {{
    sources = ["main.cpp"]
    deps = ["shared"]
    generated_headers = [artifact("scan", "header")]
}}
cpp.executable "target_only" {{
    sources = ["scanner.cpp"]
    deps = ["shared"]
}}
'''


def replace(path, contents):
    stage = path.with_suffix('.next')
    stage.write_bytes(contents)
    stage.replace(path)


def check(ycxx, ar, scope, resident, mode, host):
    scope.mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    for name, source in (
        ('consumer.cpp', 'import configured;\n'
                         'int score() { return result() + (sizeof(result()) == sizeof(short) ? 0 : 1); }\n'),
        ('scanner.cpp', 'int score(); int main() { return score(); }\n'),
        ('main.cpp', '#include "scan.hh"\nint score(); int main() { return SCANNED_SCORE + score(); }\n'),
        ('build.ycxx', manifest(mode)),
    ):
        (scope / name).write_text(source, encoding='utf-8')

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, *args)
        assert result.returncode == (diagnostic is not None), (args, result.stderr)
        if diagnostic is not None:
            assert diagnostic in result.stderr, (args, result.stderr)
        return result

    def build(*, expected=60, diagnostic=None, target='app'):
        for env in (resident, cold):
            run(env, 'build', target, '--target', host, diagnostic=diagnostic)
            if diagnostic is None:
                program = scope / namespace(host) / 'out' / target
                status = subprocess.run([program], cwd=scope, timeout=15).returncode
                assert status == expected, (mode, target, status, expected)

    try:
        provider = scope / 'provider.cppm'
        for name, result_type, value in (('host', 'short', 17), ('second', 'long', 22), ('target', 'long', 42)):
            provider.write_text(f'export module configured;\nexport {result_type} result() {{ return {value}; }}\n',
                                encoding='utf-8')
            driver = ('cxx', '-std=c++26', f'-fcompat={mode}')
            run(cold, *driver, '--precompile', provider.name, '-o', f'{name}.ycmi')
            run(cold, *driver, '-c', provider.name, '-o', f'{name}.o')
            subprocess.run([ar, 'rcs', f'{name}.a', f'{name}.o'], cwd=scope, check=True, timeout=15)
        provider.unlink()
        _, events = traced_build(ycxx, scope, resident, mode, '--target', host, output=executable(host))
        reports = [event.get('value', '') for event in events if event.get('kind') == 'ModuleProviderReport']
        host_provider = '.ycxx/host/virtual/host_interface/provider.ycmi'
        target_provider = str(namespace(host) / 'virtual/target_interface/provider.ycmi')
        assert any('host module providers' in value and host_provider in value for value in reports), reports
        assert any(target_provider in value for value in reports), reports
        build()
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None

        plan = json.loads(run(cold, 'show', 'app', '--target', host, '--format=json').stdout)
        files = {(fact['kind'], fact['target'], fact['name'], fact['value']) for fact in plan['facts']
                 if fact['kind'] in ('module-file', 'host-module-file')}
        assert files == {('host-module-file', 'shared', 'configured', host_provider),
                         ('module-file', 'shared', 'configured', target_provider)}, files

        bmi, archive = scope / 'host.ycmi', scope / 'host.a'
        original = bmi.read_bytes(), archive.read_bytes()
        replace(bmi, b'not a compiled interface')
        build(diagnostic='invalid compiled module interface')
        build(target='target_only', expected=43)
        replace(bmi, original[0])
        build()
        replace(bmi, (scope / 'second.ycmi').read_bytes())
        replace(archive, (scope / 'second.a').read_bytes())
        build(expected=66)
        bmi.unlink()
        build(diagnostic=f"'{bmi}' is not a readable file")
        replace(bmi, original[0])
        replace(archive, original[1])
        build()

        replace(scope / 'build.ycxx', manifest(mode, host_disk=True).encode())
        build()
        bmi.unlink()
        build(diagnostic='cannot read compiled module interface')
        build(target='target_only', expected=43)
        replace(bmi, original[0])
        build()
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def check_witness(ycxx, scope, providers, resident, host):
    prepare_witness(scope)
    definition = scope / 'build.ycxx'
    manifest_text = definition.read_text(encoding='utf-8')
    source_field = 'sources = ["scanner.cc"]'
    assert manifest_text.count(source_field) == 1
    config = source_field + '''\

    module_files = [{ name = "configured", file = "host.ycmi" }]
    link_inputs = [artifact("host_object", "file")]
'''
    definition.write_text(manifest_text.replace(source_field, config) + copy_producer('host_object', 'host', 'a'),
                          encoding='utf-8')
    (scope / 'scanner.cc').write_text('import configured;\nint main() { return result(); }\n', encoding='utf-8')
    original = (providers / 'host.ycmi').read_bytes()
    bmi = scope / 'host.ycmi'
    bmi.write_bytes(original)
    (scope / 'host.a').write_bytes((providers / 'host.a').read_bytes())
    provider = scope / 'provider.cppm'
    provider.write_text('export module configured;\nexport short result() { return 17; }\n'
                        'export namespace extra {}\n', encoding='utf-8')
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    alternate = run_client(ycxx, scope, cold, 'cxx', '-std=c++26', '--precompile', provider.name, '-o', 'alternate.ycmi')
    assert alternate.returncode == 0, alternate.stderr
    provider.unlink()
    updated = (scope / 'alternate.ycmi').read_bytes()
    assert updated != original

    options = ('--target', host)

    def exports_score():
        result = run_client(ycxx, scope, resident, 'show', 'app', *options, '--format=json')
        assert result.returncode == 0, result.stderr
        facts = json.loads(result.stdout)['facts']
        return any(row['kind'] == 'value-export' and row['value'] == score_value(17) for row in facts)

    try:
        traced_build(ycxx, scope, resident, 'publish host BMI witness', *options, output=executable(host))
        assert exports_score()
        replace(bmi, updated)
        assert not exports_score(), 'show retained observations of the replaced host BMI'
        _, events = traced_build(ycxx, scope, resident, 'refresh disk BMI witness with equal host image', *options,
                                 output=executable(host))
        check_observation_reuse(events)
        assert exports_score()
        bmi.unlink()
        assert not exports_score(), 'show retained observations of the removed host BMI'
        summary, _ = traced_build(ycxx, scope, resident, 'detect a removed witness BMI', *options, succeeds=False)
        assert any('cannot read compiled module interface' in entry for entry in summary['diagnostics']), summary
        replace(bmi, original)
        traced_build(ycxx, scope, resident, 'restore host BMI witness', *options, output=executable(host))
        assert exports_score()
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    host = {('linux', 'x86_64'): LINUX, ('linux', 'aarch64'): AARCH64_LINUX, ('linux', 'arm64'): AARCH64_LINUX,
            ('darwin', 'arm64'): DARWIN}[sys.platform, platform.machine().lower()]
    with tempfile.TemporaryDirectory(prefix='ycxx-host-module-') as temporary, \
         tempfile.TemporaryDirectory(prefix='yh', dir=runtime_root('yh')) as runtime:
        root = Path(temporary).resolve()
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, sys.argv[2], root / mode, env_for(runtime), mode, host)
        check_witness(ycxx, root / 'witness', root / 'spec', env_for(runtime), host)


if __name__ == '__main__':
    main()
