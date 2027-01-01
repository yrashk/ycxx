"""C23 static structure literals in block scope (#4913)."""

import os
import sys

from c23_static_block_literals import check_block
from process import Env, failures


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_block(world, 'record', 'step', ('.y = 17', '.x = 29'),
                    (((0, 17), (0, 17)), ((29, 0), (0, 17))),
                    (('member', '.z = 9', 'z'), ('parameter', '.x = n', 'n')))
    finally:
        world.close()
    sys.exit(bool(failures))
