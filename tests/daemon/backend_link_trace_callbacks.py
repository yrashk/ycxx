"""The cached Build trace keeps backend and linker diagnostics from a fresh failure."""

import os
import sys

from frontend_trace_callbacks import check_failed_trace
from process import Env


def check_backend_callback(env):
    scope = env.scope.resolve()
    signature = '__int128 f(__int128 x, ...)'
    source = scope / 'abi.cpp'
    source.write_text(signature + ' {\n  return x;\n}\n', encoding='utf-8')
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-c', source.name]
    cause = '128-bit integers in variadic functions are unsupported'
    help_line = 'help: use a non-variadic signature'
    report = check_failed_trace(env, flags, 'Lower', (('1;31', cause), ('1;32', help_line)))
    assert 'abi.cpp:1:1: error:' in report and f'  1 | {signature} {{' in report, report
    assert '    | ^~~~~~~~~~~~~~~~~~~~~~~~~~~' in report, report
    source.write_text('__int128 f(__int128 x) { return x; }\n', encoding='utf-8')
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')


def check_link_callback(env):
    scope = env.scope.resolve()
    (scope / 'first.cpp').write_text('int publish(int n) { return n; }\n')
    second = scope / 'second.cpp'
    second.write_text('int publish(int) { return 1; }\n')
    # The linker must be reached even where a hosted C++ runtime was not configured.
    flags = ['--target=arm64-apple-darwin', '-dynamiclib', '-nostdlib', '-fPIC',
             'first.cpp', second.name, '-o', 'libduplicate.dylib']
    duplicate = "duplicate symbol 'publish(int)' (linker name __Z7publishi) in first.o and second.o"
    report = check_failed_trace(env, flags, 'Link', (('1;31', duplicate),))
    assert duplicate in report, report
    second.write_text('int another(int) { return 1; }\n')
    repaired = env.cxx(flags, scope, env.daemon)
    assert repaired == (0, b'', b''), repaired
    assert (scope / 'libduplicate.dylib').is_file()


if __name__ == '__main__':
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        check_backend_callback(env)
        check_link_callback(env)
    finally:
        env.close()
