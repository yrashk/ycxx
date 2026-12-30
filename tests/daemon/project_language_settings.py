"""Project translation-unit settings and source language selection (#1919, #3416, #3419).

`compat` selects `-fcompat=` for a target's sources, and a target without one takes its
libraries' mode; a different mode is an error. `proposals` enables proposals for a target's own
sources, and a library's `public_proposals` for its dependents' too. `ycxx show` reports where
each came from.
"""

import json
from pathlib import Path
import shutil
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client, traced_build
from project_inspection import check_dependency_graph, check_location, dependency_edge
from runtime_dir import runtime_root


def write(scope, definition, sources):
    scope.mkdir(exist_ok=True)
    (scope / 'build.ycxx').write_text(definition, encoding='utf-8')
    for name, text in sources.items():
        path = scope / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')


def build(ycxx, scope, env):
    return run_client(ycxx, scope, env, 'build', 'app')


def facts(ycxx, scope, env):
    p = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert p.returncode == 0, p.stderr
    return {(f['kind'], f['target'], f['name']): f for f in json.loads(p.stdout)['facts']}


def check_compat(ycxx, root, env):
    """The mode reaches the compile: `__cplusplus` is the draft's in spec mode, GCC's in gcc mode."""
    scope = root / 'compat'
    gcc_only = '#if __cplusplus != 202400L\n#error not gcc mode\n#endif\n'
    write(scope, '''\
cpp.library "core" {
    sources = ["core.cc"]
    compat = "gcc"
}
cpp.executable "app" {
    sources = ["main.cc"]
    deps = ["core"]
}
''', {'core.cc': gcc_only + 'int core() { return 3; }\n',
      'main.cc': gcc_only + 'int core();\nint main() { return core() - 3; }\n'})
    p = build(ycxx, scope, env)
    assert p.returncode == 0, p.stderr
    got = facts(ycxx, scope, env)
    assert got[('compat', 'core', 'mode')]['value'] == 'gcc', got
    assert got[('compat', 'core', 'mode')]['origin'] == 'declared in compat', got
    assert got[('compat', 'app', 'mode')]['origin'] == 'inherited from core', got

    # A different mode than a library's is an error at the field.
    write(scope, (scope / 'build.ycxx').read_text().replace('deps = ["core"]', 'deps = ["core"]\n    compat = "clang"'), {})
    p = build(ycxx, scope, env)
    assert p.returncode != 0 and "'app' uses compatibility mode 'clang' and 'core' uses 'gcc'" in p.stderr, p.stderr
    write(scope, (scope / 'build.ycxx').read_text().replace('compat = "clang"', 'compat = "msvc"'), {})
    p = build(ycxx, scope, env)
    assert p.returncode != 0 and "unknown compatibility mode 'msvc'" in p.stderr, p.stderr


def check_proposals(ycxx, root, env):
    """A library's public proposal reaches its dependent's sources, which ycxx lowers."""
    scope = root / 'proposals'
    write(scope, '''\
cpp.library "core" {
    sources = ["core.cc"]
    public_proposals = ["p2688r6"]
}
cpp.executable "app" {
    sources = ["main.cc"]
    deps = ["core"]
}
''', {'core.cc': 'int core() { return 3; }\n',
      # The error is in the handler, on line 4: the selection was lowered, not misparsed.
      'main.cc': '// app\nint main() {\n  return match (7) {\n    case 7 => not_declared;\n    case _ => 1;\n  };\n}\n'})
    p = build(ycxx, scope, env)
    assert p.returncode != 0, p.stderr
    assert "main.cc:4:" in p.stderr and "not_declared" in p.stderr, p.stderr
    # The build expanded the standard rules, so `show` can resolve the targets.
    got = facts(ycxx, scope, env)
    declared = got[('proposal', 'core', 'p2688r6')]
    assert declared['origin'] == 'declared in public_proposals' and declared['line'] == 3, declared
    assert got[('proposal', 'app', 'p2688r6')]['origin'] == 'inherited from core (public_proposals)', got

    # Unknown names, and public_proposals outside a library, are errors at the field.
    write(scope, (scope / 'build.ycxx').read_text().replace('"p2688r6"', '"p9999r0"'), {})
    p = build(ycxx, scope, env)
    assert p.returncode != 0 and "unknown proposal 'p9999r0' (known: p2688r6)" in p.stderr, p.stderr
    write(scope, '''\
cpp.executable "app" {
    sources = ["main.cc"]
    public_proposals = ["p2688r6"]
}
''', {})
    p = build(ycxx, scope, env)
    assert p.returncode != 0 and 'public_proposals requires a library target' in p.stderr, p.stderr


def check_source_language(ycxx, root, env):
    scope = root / 'source-language'
    definition = '''\
cpp.executable "app" {{
    sources = {sources}
    compat = "gcc"
}}
'''
    explicit_cxx = '[{path = "entry.c", language = "c++"}, "helper.cpp"]'
    gcc_only = '#if __cplusplus != 202400L\n#error expected the GCC C++ profile\n#endif\n'
    write(scope, definition.format(sources=explicit_cxx), {
        'entry.c': gcc_only + 'int helper(void);\nint main(void) { return helper() - 23; }\n',
        'helper.cpp': gcc_only + 'int helper(void) { return 23; }\n',
    })
    assert daemon_identity(ycxx, scope, env) is None
    p = build(ycxx, scope, env)
    assert p.returncode == 0, p.stderr
    daemon = daemon_identity(ycxx, scope, env)
    assert daemon is not None
    executable = scope / '.ycxx/out/app'
    p = run_client(executable, scope, env)
    assert p.returncode == 0, p.stderr
    published = executable.read_bytes()

    got = facts(ycxx, scope, env)
    manifest_line = definition.format(sources=explicit_cxx).splitlines()[1]
    for source in ('entry.c', 'helper.cpp'):
        item = got['source', 'app', source]
        assert item['value'] == source and item['origin'] == 'declared in sources', item
        assert (item['line'], item['column']) == (2, manifest_line.index(f'"{source}"') + 1), item

    # Change only the manifest so the resident build sees the same bytes in two language modes.
    mismatched = (
        ('["entry.c", "helper.cpp"]', 'entry.c'),
        ('[{path = "entry.c", language = "c++"}, {path = "helper.cpp", language = "c"}]', 'helper.cpp'),
    )
    for sources, source in mismatched:
        write(scope, definition.format(sources=sources), {})
        p = build(ycxx, scope, env)
        errors = [line for line in p.stderr.splitlines() if ': error:' in line]
        assert p.returncode == 1 and len(errors) == 1, p.stderr
        assert f'{source}:2:' in errors[0] and 'expected the GCC C++ profile' in errors[0], p.stderr
        assert executable.read_bytes() == published, source

    write(scope, definition.format(sources=explicit_cxx), {})
    p = build(ycxx, scope, env)
    assert p.returncode == 0, p.stderr
    p = run_client(executable, scope, env)
    assert p.returncode == 0, p.stderr
    assert executable.read_bytes() == published and daemon_identity(ycxx, scope, env) == daemon

    invalid = (
        ('[{path = "entry.c", language = "rust"}]', 'unknown source language "rust"'),
        ('[{path = "entry.c"}]', "requires exactly 'path' and 'language' fields"),
        ('[{path = "entry.c", language = "c", extra = "value"}]', "requires exactly 'path' and 'language' fields"),
        ('[{path = [], language = "c"}]', 'expected a source path'),
        ('[{path = "entry.c", language = []}]', 'expected a source language'),
        ('["entry.c", {path = "entry.c", language = "c++"}]', 'duplicate source'),
        ('[{path = "../outside.h", language = "c"}]', "C source path '../outside.h' contains a '..' component"),
        ('["../outside.c"]', "C source path '../outside.c' contains a '..' component"),
        ('[{path = "../outside.c", language = "c++"}]', "C++ source path '../outside.c' contains a '..' component"),
        ('["../outside.cpp"]', "C++ source path '../outside.cpp' contains a '..' component"),
    )
    for sources, diagnostic in invalid:
        write(scope, definition.format(sources=sources), {})
        p = build(ycxx, scope, env)
        assert p.returncode != 0 and 'build.ycxx:2:' in p.stderr and diagnostic in p.stderr, p.stderr


def check_native_source_language(ycxx, root, env):
    scope = root / 'native-source-language'
    definition = '''\
cpp.executable "app" {
    sources = ["main.cpp", {path = "helper.cpp", language = "c"}]
    compat = "gcc"
}
'''
    helper = '''\
#if defined(__cplusplus) || __STDC_VERSION__ != 202311L
#error expected a C23 translation unit
#endif
int compute(int);
int compute(int value) {
  return (value + 3) * 2;
}
'''
    jump = helper.replace('  return', '  goto done;\ndone:\n  return')
    write(scope, definition, {
        'main.cpp': '#if __cplusplus != 202400L\n#error expected the GCC C++ profile\n#endif\n'
                    'extern "C" int compute(int);\nint main() { return compute(7); }\n',
        'helper.cpp': helper,
    })
    executable = scope / '.ycxx/out/app'

    def check_program(runtime_env):
        p = build(ycxx, scope, runtime_env)
        assert p.returncode == 0, p.stderr
        result = run_client(executable, scope, runtime_env)
        assert result.returncode == 20 and not result.stdout and not result.stderr, result
        return executable.read_bytes()

    assert daemon_identity(ycxx, scope, env) is None
    original = check_program(env)
    daemon = daemon_identity(ycxx, scope, env)
    assert daemon is not None
    write(scope, definition, {'helper.cpp': jump})
    jumping = check_program(env)
    assert daemon_identity(ycxx, scope, env) == daemon
    write(scope, definition, {'helper.cpp': jump.replace('done:', 'other:')})
    p = build(ycxx, scope, env)
    errors = [line for line in p.stderr.splitlines() if ': error:' in line]
    assert p.returncode == 1 and len(errors) == 1, p.stderr
    assert 'helper.cpp:6:8: error: C goto target is not defined in this function' in errors[0], p.stderr
    assert executable.read_bytes() == jumping
    write(scope, definition, {'helper.cpp': helper})
    assert check_program(env) == original and daemon_identity(ycxx, scope, env) == daemon

    run_client(ycxx, scope, env, 'ctl', 'shutdown')
    shutil.rmtree(scope / '.ycxx')
    with tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime:
        cold = env_for(runtime)
        try:
            assert check_program(cold) == original
        finally:
            run_client(ycxx, scope, cold, 'ctl', 'shutdown')


def check_mixed_source_routes(ycxx, root, env):
    scope = root / 'mixed-source-routes'
    cold = {key: value for key, value in env.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    executable = '.ycxx/out/app'
    glob = 'glob("auto/*")'
    artifacts = {'gen_c': 'generated.c', 'gen_cxx': 'generated.C'}
    artifact_sources = {producer: f'artifact("{producer}", "source")' for producer in artifacts}
    cxx_only = '#if __cplusplus != 202400L\n#error expected the GCC C++ profile\n#endif\n'
    c_only = '#if defined(__cplusplus) || __STDC_VERSION__ != 202311L\n#error expected a C23 translation unit\n#endif\n'
    main_default = '"main.C"'

    def manifest(entry, helper, main=main_default):
        generators = ''.join(f'''\
generate "{producer}" {{
    tool = "/bin/cp"
    args = [input("template"), output("source")]
    inputs = {{ template = "{producer}.in" }}
    outputs = {{ source = "{path}" }}
}}
''' for producer, path in artifacts.items())
        sources = ', '.join([entry, helper, main, glob, *artifact_sources.values()])
        return generators + f'''\
cpp.executable "app" {{
    sources = [{sources}]
    compat = "gcc"
}}
'''

    def dual(name, cpp_value, c_value):
        return ('#include "bridge.h"\n#if defined(__cplusplus)\n' + cxx_only +
                f'extern "C" int {name}(void) {{ return {cpp_value}; }}\n#else\n' + c_only +
                f'int {name}(void) {{ return {c_value}; }}\n#endif\n')

    fixture = {
        'bridge.h': '''\
#ifdef __cplusplus
extern "C" {
#endif
int entry_result(void);
int helper_result(void);
int glob_c(void);
int glob_cxx(void);
int generated_c(void);
int generated_cxx(void);
#ifdef __cplusplus
}
#endif
''',
        'entry.c': dual('entry_result', 11, 23),
        'helper.cpp': dual('helper_result', 31, 43),
        'main.C': cxx_only + '#ifdef __cplusplus\n#include "bridge.h"\nint main() {\n'
                  '  return entry_result() + helper_result() + glob_c() + glob_cxx()\n'
                  '       + generated_c() + generated_cxx();\n}\n'
                  '#else\nint main(void) { return 0; }\n#endif\n',
        'auto/lower.c': c_only + 'int glob_c(void) { return 7; }\n',
        'auto/upper.C': cxx_only + 'extern "C" int glob_cxx(void) { return 13; }\n',
        'gen_c.in': c_only + 'int generated_c(void) { return 17; }\n',
        'gen_cxx.in': cxx_only + 'extern "C" int generated_cxx(void) { return 19; }\n',
    }
    explicit_cxx = '{path = "entry.c", language = "c++"}'
    explicit_c = '{path = "helper.cpp", language = "c"}'
    initial = manifest(explicit_cxx, '"helper.cpp"')
    states = (
        ('overridden C++', initial, 'C++', 'C++', 98, {'entry.c', 'helper.cpp'}),
        ('default C', manifest('"entry.c"', '"helper.cpp"'), 'C', 'C++', 110, {'entry.c'}),
        ('overridden C', manifest('"entry.c"', explicit_c), 'C', 'C', 122, {'helper.cpp'}),
        ('restored', initial, 'C++', 'C++', 98, set()),
    )
    virtual = {producer: f'.ycxx/virtual/{producer}/{name}' for producer, name in artifacts.items()}

    def trace_languages(events, directory, expected, required):
        observed = {}
        for event in events:
            if event.get('kind') != 'SourceOf':
                continue
            path = event.get('span', {}).get('file', '')
            source = Path(path)
            if source.is_absolute():
                if not source.is_relative_to(directory):
                    continue
                source = source.relative_to(directory)
            name = source.as_posix()
            if name not in expected:
                continue
            language = expected[name]
            standard = 'c23' if language == 'C' else 'c++26'
            value = f'language {language}\nstandard {standard}\ncompatibility gcc'
            assert event.get('value') == value, (name, event)
            observed[name] = value
        assert required <= observed.keys(), (required, observed)
        return observed

    def run_project(directory, run_env, label, expected, required, exit_status):
        _, events = traced_build(ycxx, directory, run_env, label)
        program = directory / executable
        result = run_client(program, directory, run_env)
        assert (result.returncode, result.stdout, result.stderr) == (exit_status, '', ''), (label, result)
        return program.read_bytes(), trace_languages(events, directory, expected, required)

    write(scope, initial, fixture)
    assert daemon_identity(ycxx, scope, env) is None
    daemon = None
    for i, (label, definition, entry_language, helper_language, exit_status, changed) in enumerate(states):
        write(scope, definition, {})
        expected = {'entry.c': entry_language, 'helper.cpp': helper_language, 'main.C': 'C++',
                    'auto/lower.c': 'C', 'auto/upper.C': 'C++', virtual['gen_c']: 'C', virtual['gen_cxx']: 'C++'}
        fresh = root / f'mixed-source-cold-{i}'
        write(fresh, definition, fixture)
        _, cold_trace = run_project(fresh, cold, f'cold {label}', expected, expected.keys(), exit_status)
        required = expected.keys() if i == 0 else changed
        image, resident_trace = run_project(scope, env, f'resident {label}', expected, required, exit_status)
        assert all(cold_trace[name] == value for name, value in resident_trace.items()), resident_trace
        if daemon is None:
            original = image
            daemon = daemon_identity(ycxx, scope, env)
            assert daemon is not None
        assert daemon_identity(ycxx, scope, env) == daemon
    assert image == original, 'restoring only the manifest must restore the original executable'

    shown = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert shown.returncode == 0, shown.stderr
    plan = json.loads(shown.stdout)
    indexed = {(row['kind'], row['target'], row['name']): row for row in plan['facts']}
    for route, origin, spelling in (
        ('main.C', 'declared in sources', main_default),
        ('auto/lower.c', glob, glob),
        ('auto/upper.C', glob, glob),
        *((virtual[producer], ref, ref) for producer, ref in artifact_sources.items()),
    ):
        fact = indexed['source', 'app', route]
        assert fact['value'] == route and fact['origin'] == origin, fact
        check_location(fact, initial, spelling)
    for producer, path in virtual.items():
        assert indexed['output', producer, 'source']['value'] == path, indexed
    check_dependency_graph(plan, [
        dependency_edge(initial, 'app', producer, 'sources', ref, output='source')
        for producer, ref in artifact_sources.items()
    ])

    write(scope, manifest(explicit_cxx, '"helper.cpp"', '{path = "main.C", language = "c"}'), {})
    rejected = build(ycxx, scope, env)
    errors = [line for line in rejected.stderr.splitlines() if ': error:' in line]
    assert rejected.returncode == 1 and len(errors) == 1 and 'main.C:2:' in errors[0] and \
        'expected the GCC C++ profile' in errors[0], rejected.stderr
    assert (scope / executable).read_bytes() == original
    write(scope, initial, {})
    repaired = build(ycxx, scope, env)
    assert repaired.returncode == 0 and (scope / executable).read_bytes() == original, repaired.stderr
    assert daemon_identity(ycxx, scope, env) == daemon


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-language-settings-') as workspace,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        root = Path(workspace).resolve()
        env = env_for(runtime)
        checks = (
            ('compat', check_compat),
            ('proposals', check_proposals),
            ('source-language', check_source_language),
            ('native-source-language', check_native_source_language),
            ('mixed-source-routes', check_mixed_source_routes),
        )
        for name, check in checks:
            try:
                check(ycxx, root, env)
            finally:
                run_client(ycxx, root / name, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
