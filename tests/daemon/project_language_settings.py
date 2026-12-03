"""C++ target settings for the translation unit's language: `compat` and `proposals` (#1919).

`compat` selects `-fcompat=` for a target's sources, and a target without one takes its
libraries' mode; a different mode is an error. `proposals` enables proposals for a target's own
sources, and a library's `public_proposals` for its dependents' too. `ycxx show` reports where
each came from.
"""

import json
from pathlib import Path
import sys
import tempfile

from project_build import env_for, run_client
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


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-language-settings-') as workspace,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        root = Path(workspace).resolve()
        env = env_for(runtime)
        for check in (check_compat, check_proposals):
            try:
                check(ycxx, root, env)
            finally:
                run_client(ycxx, root, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
