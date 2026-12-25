"""Check hosted propagation before and after the active union member's lifetime begins (#738, #203)."""

import os
from pathlib import Path
import sys
import tempfile

from linux_compile import run


def main():
    ycxx, peer, readelf = sys.argv[1:]
    sources = Path(__file__).with_suffix('').resolve()
    target = [ycxx, 'cxx', '--target=x86_64-pc-linux-gnu']
    cold = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1')
    with tempfile.TemporaryDirectory(prefix='ycxx-union-unwind-') as scope:
        for source, consumer in (('constructor', 'peer'), ('controls', 'controls_peer')):
            run([*target, '-c', sources / f'{source}.cpp', '-o', 'constructor.o'], scope, cold)
            metadata = run([readelf, '--wide', '--sections', '--relocs', 'constructor.o'], scope, cold)
            for name in ('.gcc_except_table', '.eh_frame', '__gxx_personality_v0', '_Unwind_Resume'):
                assert name in metadata, metadata
            assert '__cxa_begin_catch' not in metadata and '__cxa_end_catch' not in metadata, metadata
            for opt in ('-O0', '-O2'):
                run([peer, '-std=c++26', '-pedantic-errors', '-fno-lto', opt,
                     sources / f'{consumer}.cpp', 'constructor.o', '-o', 'mixed'], scope, cold)
                run(['./mixed'], scope, cold)

        # Shapes the first hosted profile refused (#738) now take the general landing pads (#203):
        # a second body call, a caller that returns a value and a constructor template.
        original = (sources / 'constructor.cpp').read_text()
        widened = Path(scope) / 'widened.cpp'
        for source in (
            original.replace('{ external_throw(); }', '{ external_throw(); external_throw(); }'),
            original.replace('void probe() { Storage object; }',
                             'int probe_value() { Storage object; return 0; }\nvoid probe() { probe_value(); }'),
            original.replace('Storage() :', 'template<class T> Storage(T) :').replace('Storage object;',
                                                                                 'Storage object(0);'),
        ):
            widened.write_text(source)
            run([*target, '-c', widened, '-o', 'constructor.o'], scope, cold)
            run([peer, '-std=c++26', '-pedantic-errors', '-fno-lto', '-O2', sources / 'peer.cpp', 'constructor.o',
                 '-o', 'mixed'], scope, cold)
            run(['./mixed'], scope, cold)

if __name__ == '__main__':
    main()
