"""Check configured named-module cycles and edited diagnostics (#2874)."""

from pathlib import Path
import re
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root


CYCLE = {
    'm1.cppm': 'export module M1;\nimport M2;\n',
    'm2.cppm': 'export module M2;\nimport M3;\n',
    'm3.cppm': 'export module M3;\nimport M1;\n',
}
ERROR = re.compile(r"(m[123]\.cppm):(\d+):\d+: error: ([^\n]+)")


def check(ycxx, scope, resident, mode):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    for path, content in CYCLE.items():
        (scope / path).write_text(content, encoding='utf-8')

    def compare(cycles=(), sources=tuple(CYCLE), allow_unloaded=False):
        expected = [(path, line, f"import of '{module}' forms a cyclic interface dependency")
                    for path, line, module in cycles]
        verdicts = []
        for env in (resident, cold):
            result = run_client(ycxx, scope, env, 'cxx', '-std=c++26', f'-fcompat={mode}',
                                '-fsyntax-only', *sources)
            diagnostics = expected
            if allow_unloaded and result.returncode == 1:
                diagnostics = [('m1.cppm', '2', "loading named module 'M2' is not supported yet"),
                               ('m2.cppm', '2', "loading named module 'M3' is not supported yet")]
            assert result.returncode == bool(diagnostics), (mode, result.stderr)
            actual = sorted(ERROR.findall(result.stderr))
            assert actual == diagnostics, (mode, result.stderr)
            assert result.stderr.count(' error: ') == len(diagnostics), (mode, result.stderr)
            verdicts.append((result.returncode, actual))
        assert verdicts[0] == verdicts[1], (mode, verdicts)

    all_sites = [('m1.cppm', '2', 'M2'), ('m2.cppm', '2', 'M3'), ('m3.cppm', '2', 'M1')]
    try:
        compare(all_sites)
        daemon = daemon_identity(ycxx, scope, resident)
        assert daemon is not None
        (scope / 'primary.cppm').write_text('export module sample;\nexport int needed();\n', encoding='utf-8')
        (scope / 'implementation.cpp').write_text(
            'module sample;\nint use() { return needed(); }\n', encoding='utf-8',
        )
        compare(all_sites, sources=(*CYCLE, 'primary.cppm', 'implementation.cpp'))
        replace_source(scope, 'm3.cppm', 'export module M3;\n\nexport import M1;\n')
        compare([*all_sites[:2], ('m3.cppm', '3', 'M1')])

        # Breaking the cycle leaves an acyclic chain of explicit interface imports.
        replace_source(scope, 'm3.cppm', 'export module M3;\n')
        compare(allow_unloaded=True)
        replace_source(scope, 'm3.cppm', CYCLE['m3.cppm'])
        compare(all_sites)

        # An ordinary importer of an import-free primary remains supported.
        (scope / 'consumer.cpp').write_text('import M3;\nint main() { return 0; }\n', encoding='utf-8')
        replace_source(scope, 'm3.cppm', 'export module M3;\n')
        compare(sources=('consumer.cpp', 'm3.cppm'))
        assert daemon_identity(ycxx, scope, resident) == daemon
    finally:
        run_client(ycxx, scope, resident, 'ctl', 'shutdown')


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='ycxx-module-cycle-') as temporary, \
         tempfile.TemporaryDirectory(prefix='ym', dir=runtime_root('ym')) as runtime:
        for mode in ('spec', 'gcc', 'clang'):
            check(ycxx, Path(temporary).resolve() / mode, env_for(runtime), mode)


if __name__ == '__main__':
    main()
