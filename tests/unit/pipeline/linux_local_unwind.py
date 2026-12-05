"""Destroy pending locals and temporaries when a call unwinds through a hosted Linux frame (#1929),
discharge the exceptional obligations of objects under construction or destruction (#1932),
unwind a throw-expression through them (#2162), and let an exception through frames with nothing
to destroy (#1931). A thrown class object is built in the runtime's exception memory (#2050).

The scenarios run linked with a native peer that throws and catches. The same peer checks the
peer compiler's own build of them, which makes it the oracle for the destruction order.
"""

import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile

from linux_compile import run


def main():
    ycxx, peer, readelf = sys.argv[1:]
    sources = Path(__file__).with_suffix('').resolve()
    target = [ycxx, 'cxx', '--target=x86_64-pc-linux-gnu']
    cold = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1')
    native = [peer, '-std=c++26', '-pedantic-errors', '-fno-lto']
    with tempfile.TemporaryDirectory(prefix='ycxx-local-unwind-') as scope:
        parts = (('checked', 'peer.cpp'), ('scenarios', 'scenarios_peer.cpp'), ('obligations', 'obligations_peer.cpp'),
                 ('throws', 'throws_peer.cpp'), ('arrays', 'arrays_peer.cpp'), ('frames', 'frames_peer.cpp'),
                 ('class_throws', 'class_throws_peer.cpp'))
        for part, _ in parts:
            run([*target, '-c', sources / f'{part}.cpp', '-o', f'{part}.o'], scope, cold)
            run([*native, '-O1', '-c', sources / f'{part}.cpp', '-o', f'{part}-native.o'], scope, cold)
        metadata = run([readelf, '--wide', '--sections', '--relocs', 'checked.o'], scope, cold)
        for name in ('.gcc_except_table', '.eh_frame', '__gxx_personality_v0', '_Unwind_Resume'):
            assert name in metadata, metadata
        assert '__cxa_begin_catch' not in metadata and '__cxa_end_catch' not in metadata, metadata
        for opt in ('-O0', '-O2'):
            for suffix in ('', '-native'):
                for part, peer_source in parts:
                    run([*native, opt, sources / peer_source, f'{part}{suffix}.o', '-o', 'mixed'], scope, cold)
                    run(['./mixed'], scope, cold)

        # Linked and run by ycxx alone, without an exception.
        run([*target, sources / 'reduction.cpp', '-o', 'reduction'], scope, cold)
        run(['./reduction'], scope, cold)

        nonthrowing = Path(scope) / 'nonthrowing.cpp'
        nonthrowing.write_text((sources / 'checked.cpp').read_text().replace('void may_throw();',
                                                                            'void may_throw() noexcept;'))
        run([*target, '-c', nonthrowing, '-o', 'nonthrowing.o'], scope, cold)
        assert '.gcc_except_table' not in run([readelf, '--sections', 'nonthrowing.o'], scope, cold)
        # A noexcept frame terminates the exception instead (#1931).
        run([*target, '-c', sources / 'terminating.cpp', '-o', 'terminating.o'], scope, cold)
        metadata = run([readelf, '--wide', '--sections', '--relocs', 'terminating.o'], scope, cold)
        assert '.gcc_except_table' in metadata and '_Unwind_Resume' not in metadata, metadata
        run([*native, '-O1', '-c', sources / 'terminating.cpp', '-o', 'terminating-native.o'], scope, cold)
        for suffix in ('', '-native'):
            run([*native, '-O2', sources / 'terminating_peer.cpp', f'terminating{suffix}.o', '-o', 'terminating'],
                scope, cold)
            result = subprocess.run(['./terminating'], cwd=scope, env=cold, capture_output=True, timeout=30)
            assert result.returncode == -signal.SIGABRT and b'terminate called' in result.stderr, result
        # A destructor that may throw while the others are pending has no landing pad here. The
        # diagnostic is at the call it refuses (#1938).
        source = sources / 'throwing_destructor.cpp'
        run([*target, '-fsyntax-only', source], scope, cold)
        run([*target, '-c', source, '-o', 'rejected.o'], scope, cold,
            error='throwing_destructor.cpp:10:5: error: function_ir: a potentially throwing call with an unsupported local unwind cleanup')
        assert not (Path(scope) / 'rejected.o').exists()


if __name__ == '__main__':
    main()
