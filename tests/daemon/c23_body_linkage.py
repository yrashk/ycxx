"""C++26 [dcl.link]/5. Edit lexical linkage independently of inherited C names (#4921)."""

import os
from pathlib import Path
import sys

from c23_static_arrays import C_PROFILES, TARGETS, compile_pair
from process import Env, failures


def check_body_linkage(world):
    cases = Path(__file__).resolve().parents[1] / 'own/callback-linkage'
    source = world.scope / 'body.cpp'
    original = (cases / 'body.accept.cpp').read_text()
    arity = (cases / 'body-arity.reject.cpp').read_text()
    # Each edit changes one side of a function type comparison. The
    # inherited definition retains exactly the same external C name.
    edits = (
        ('extern "C" int single', 'int single'),
        ('extern "C++" {', 'extern "C" {'),
        ('extern "C" typedef int (*Read)', 'typedef int (*Read)'),
        ('int inherited(int n)', 'extern "C" int inherited(int n)'),
    )
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c++26', '-nostdinc', f'--target={target}', f'-fcompat={profile}']

            def compile_text(text, error_line=None):
                (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
                if error_line is None:
                    assert status == 0 and not diagnostics and binary, (options, diagnostics)
                else:
                    assert status == 1 and binary is None, (options, diagnostics)
                    assert f'{source.name}:{error_line}:' in diagnostics, (options, diagnostics)
                return binary

            before = compile_text(original)
            if pid is None:
                pid = world.pid()
            prefix = b'_' if target == 'arm64-apple-darwin' else b''
            assert prefix + b'inherited' in before.split(b'\0'), options
            for index, (old, new) in enumerate(edits):
                assert original.count(old) == 1, old
                edited = original.replace(old, new)
                checks = [i for i, line in enumerate(edited.splitlines(), 1) if 'static_assert(' in line]
                assert len(checks) == len(edits)
                compile_text(edited, checks[index] if profile == 'spec' else None)
                assert compile_text(original) == before, (options, old)
            # Merging otherwise identical function types in peer modes
            # must never hide an incompatible adjusted parameter list.
            [bad] = [i for i, line in enumerate(arity.splitlines(), 1) if '//! error' in line]
            compile_text(arity, bad)
            assert compile_text(original) == before, options
            world.same_daemon(f'C++ callback body linkage in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_body_linkage(world)
    finally:
        world.close()
    sys.exit(bool(failures))
