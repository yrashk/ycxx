"""Check the private boundary in source and compiled named interfaces (#2895)."""

from pathlib import Path
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from runtime_dir import runtime_root


PROVIDER = '''\
export module private_api;
export int answer();
namespace public_api { export int mirror(); }
module :private;
int secret() { return 41; }
int answer() { return secret() + 1; }
int public_api::mirror() { return answer(); }
'''

PLACEMENT = (
    'module :private;\n',
    'export module private_api:part;\nmodule :private;\n',
    'module private_api:part;\nmodule :private;\n',
    'module private_api;\nmodule :private;\n',
    'export module private_api;\nnamespace scope {\nmodule :private;\n}\n',
    'export module private_api;\nmodule :private;\nmodule :private;\n',
)


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    cold = dict(resident, YCXX_NO_DAEMON='1')
    cold.pop('YCXX_DAEMON')
    provider = scope / 'provider.cppm'
    artifact = scope / 'private.ycmi'
    mapping = f'-fmodule-file=private_api={artifact.name}'
    (scope / 'consumer.cpp').write_text(
        'import private_api;\nint main() { return public_api::mirror() == answer() ? answer() : 1; }\n',
        encoding='utf-8')
    (scope / 'hidden.cpp').write_text('import private_api;\nint main() { return secret(); }\n', encoding='utf-8')

    def run(env, *args, diagnostic=None):
        result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}', *args)
        if diagnostic is None:
            assert result.returncode == 0, (mode, args, result.stderr)
        else:
            assert result.returncode == 1 and diagnostic in result.stderr, (mode, args, result.stderr)

    def syntax(env, text, diagnostic=None):
        (scope / 'syntax.cppm').write_text(text, encoding='utf-8')
        run(env, '-fsyntax-only', 'syntax.cppm', diagnostic=diagnostic)

    def link(env, *inputs, expected):
        run(env, *inputs, '-o', 'program')
        result = subprocess.run([scope / 'program'], cwd=scope, timeout=15)
        assert result.returncode == expected, (mode, inputs, result.returncode, expected)

    try:
        for env in (cold, resident):
            for text in PLACEMENT:
                syntax(env, text, 'only once at the top level of a primary module interface')
            if mode == 'gcc':
                syntax(env, PROVIDER, 'private module fragments are not supported yet')
                continue
            syntax(env, 'export module private_api;\nmodule :private;\nexport int bad();\n',
                   'an export declaration must appear at namespace scope in a module interface purview')
            syntax(env, 'export module private_api;\nmodule :private;\nint non_import;\nimport other;\n',
                   'a module import must appear')
            unavailable_import = "loading named module 'other' is not supported yet"
            public_first = 'a module import must appear' if mode == 'clang' else unavailable_import
            syntax(env, 'export module private_api;\nint public_decl;\nmodule :private;\nimport other;\n', public_first)
            syntax(env, 'export module private_api;\nmodule :private;\nimport other;\n', unavailable_import)
            syntax(env, 'export module private_api;\nexport inline int f();\nmodule :private;\n'
                        'inline int f() { return 4; }\n', "inline 'f' must be defined in the same definition domain")
            definition_domain = 'must be defined in the same definition domain' if mode == 'spec' else None
            syntax(env, 'export module private_api;\ninline int f() { return 4; }\nmodule :private;\nint f();\n',
                   definition_domain)
            syntax(env, 'export module private_api;\nextern inline int x;\nmodule :private;\ninline int x = 4;\n',
                   definition_domain)

        if mode == 'gcc':
            return

        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        provider.write_text(PROVIDER, encoding='utf-8')
        run(cold, '--precompile', provider.name, '-o', artifact.name)
        original = artifact.read_bytes()
        assert original.startswith(b'ycxxBMI\x01'), (mode, original[:8])
        for value in (41, 29, 41):
            provider.write_text(PROVIDER.replace('return 41;', f'return {value};'), encoding='utf-8')
            for env in (resident, cold):
                link(env, provider.name, 'consumer.cpp', expected=value + 1)
                run(env, '-fsyntax-only', provider.name, 'hidden.cpp', diagnostic="use of undeclared identifier 'secret'")
                run(env, '--precompile', provider.name, '-o', artifact.name)
                assert artifact.read_bytes() == original, (mode, value)
            run(cold, '-c', provider.name, '-o', 'provider.o')
            provider.unlink()
            for env in (resident, cold):
                link(env, mapping, 'consumer.cpp', 'provider.o', expected=value + 1)
                run(env, '-fsyntax-only', mapping, 'hidden.cpp', diagnostic="use of undeclared identifier 'secret'")
            assert daemon_identity(ycxx, scope, resident) == daemon

        misplaced = PROVIDER.replace('module :private;\n', '').replace(
            'export int answer();', 'module :private;\nexport int answer();')
        provider.write_text(misplaced, encoding='utf-8')
        for env in (resident, cold):
            run(env, '-fsyntax-only', provider.name, 'consumer.cpp', diagnostic='an export declaration must appear')
        provider.write_text(PROVIDER, encoding='utf-8')
        link(resident, provider.name, 'consumer.cpp', expected=42)
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-private-fragment-') as temporary, \
         tempfile.TemporaryDirectory(prefix='yp', dir=runtime_root('yp')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary) / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
