"""Preserve C and C++ function names across resident object rebuilds (#3954)."""

from pathlib import Path
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client
from project_build_watch import replace_source
from runtime_dir import runtime_root

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'unit/pipeline'))
from string_builtin_symbols import elf_symbols


def check(compiler, scope, resident, mode, named):
    scope.mkdir()
    (scope / '.ycxx').mkdir()
    cold = {key: value for key, value in resident.items() if key != 'YCXX_DAEMON'}
    cold['YCXX_NO_DAEMON'] = '1'
    source = 'sample.cppm' if named else 'sample.cpp'
    prefix = 'export module linkage_case;\n' if named else ''
    driver = ('cxx', '-std=c++26', '--target=x86_64-pc-linux-gnu', f'-fcompat={mode}', '-c', source)
    above = ('C++', 'C') if named else ('C', 'C++')
    expected_names = {'C': 'adjusted', 'C++': '_Z8adjustedv'}
    daemon = None
    try:
        for index, linkage in enumerate((*above, above[-1], above[0])):
            if index != 2:
                replace_source(scope, source, prefix + f'extern "{linkage}" {{ int adjusted() {{ return 17; }} }}\n')
            for case, env in (('cold', cold), ('resident', resident)):
                output = scope / f'{case}-{index}.o'
                result = run_client(compiler, scope, env, *driver, '-o', output.name)
                assert result.returncode == 0, (source, mode, case, linkage, result.stderr)
                actual = {name for name, defined in elf_symbols(output.read_bytes()) if defined}
                assert actual.intersection(expected_names.values()) == {expected_names[linkage]}, (
                    source, mode, case, linkage, actual
                )
            current = daemon_identity(compiler, scope, resident)
            assert current is not None and (daemon is None or current == daemon), (source, mode, daemon, current)
            daemon = current
    finally:
        run_client(compiler, scope, resident, 'ctl', 'shutdown')


def main():
    compiler = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-linkage-edits-') as workspace,
        tempfile.TemporaryDirectory(prefix='yl', dir=runtime_root('yb')) as runtime,
    ):
        for mode in ('spec', 'gcc', 'clang'):
            for named in (True, False):
                check(compiler, Path(workspace) / f'{mode}-{named}', env_for(runtime), mode, named)


if __name__ == '__main__':
    main()
