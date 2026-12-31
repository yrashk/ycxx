"""N3096 §§5.1.1.1, 6.2.7. Two compatible definitions stay separate across header edits (#4914)."""

import os
from pathlib import Path
import sys

from c23_procedural_peers import warmup
from c23_static_arrays import C_PROFILES, TARGETS, compile_pair
from process import Env, failures


def check(world):
    folder = Path(__file__).resolve().parents[1] / 'own/c23/ordered-records/tagged'
    header = world.scope / 'api.h'
    initial = (folder / header.name).read_text()
    sources = [(world.scope / name, (folder / name).read_text()) for name in ('main.c', 'provider.c')]
    pid = warmup(world)
    for target in TARGETS:
        for profile in C_PROFILES:
            flags = ['-std=c23', '-nostdinc', f'--target={target}', f'-fcompat={profile}']

            def objects(contents, *, invalid=False):
                header.write_text(contents)
                images = []
                for source, text in sources:
                    (status, diagnostics, image), _ = compile_pair(world, source, text, flags)
                    if invalid:
                        assert status == 1 and 'api.h:1:' in diagnostics and image is None, diagnostics
                    else:
                        assert status == 0 and not diagnostics and image, diagnostics
                        images.append(image)
                return images

            before = objects(initial)
            changed = objects(initial.replace('13', '29'))
            assert all(a != b for a, b in zip(before, changed, strict=True)), flags
            objects('#error missing bias\n', invalid=True)
            restored = objects(initial)
            assert restored == before, flags
            world.same_daemon(f'ordered C23 record edits {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
