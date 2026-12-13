"""Compare included pp-import diagnostics after moving a module declaration (#3130)."""

from pathlib import Path
import sys

from process import Env


def main():
    world = Env(str(Path(sys.argv[1]).resolve()))
    root = world.scope
    try:
        (root / 'value.h').write_text('#define OBSERVED 42\n')
        (root / 'outer.h').write_text('#include "inner.h"\n')
        (root / 'inner.h').write_text('import "value.h";\nimport dependency;\n')
        source = root / 'example.cppm'
        include = '#include "outer.h"\n'
        declaration = 'export module example;\n'
        purview = declaration + include
        for mode in ('spec', 'gcc', 'clang'):
            for prefix in (include, purview, 'module;\n' + include + declaration, purview,
                           declaration + 'module :private;\n' + include, purview):
                incoming = source.with_suffix('.incoming')
                incoming.write_text(prefix + 'int value = OBSERVED;\n')
                incoming.replace(source)
                for stage in ('-E', '-fsyntax-only'):
                    args = ['-std=c++26', f'-fcompat={mode}', stage, source.name]
                    cold, resident = (world.cxx(args, root, env) for env in (world.cold, world.daemon))
                    assert cold == resident, (mode, stage, prefix, cold, resident)
                    status, output, diagnostics = cold
                    expected = prefix == purview and (mode == 'spec' or (mode == 'gcc' and stage != '-E'))
                    message = b'an import in named module purview cannot come from file inclusion'
                    assert diagnostics.count(message) == (2 if expected else 0), (mode, stage, prefix, cold)
                    if expected:
                        assert status == 1 and b'inner.h:1:1:' in diagnostics and b'inner.h:2:1:' in diagnostics, cold
                    if stage == '-E':
                        assert status == int(expected) and b'int value = 42;' in output, cold
    finally:
        world.close()


if __name__ == '__main__':
    main()
