"""Select a temporary root that keeps ycxx's Unix socket path short enough."""

import os
import sys


def runtime_root(prefix):
    root = os.environ.get('TMPDIR') or '/tmp'
    if not os.path.isabs(root):
        root = os.path.join(os.getcwd(), root)

    # tempfile adds eight ASCII characters. The daemon appends two 16-hex hashes and '.sock'.
    socket_name = '0' * 16 + '-' + '0' * 16 + '.sock'
    socket_path = os.path.join(root, prefix + 'xxxxxxxx', socket_name)
    # sockaddr_un.sun_path includes the terminating NUL (see src/daemon/posix.cppm).
    capacity = 108 if sys.platform == 'linux' else 104
    return root if len(os.fsencode(socket_path)) < capacity else '/tmp'


def idle_exit(seconds):
    """The daemon's idle exit for a test, scaled like the harness's timeouts in a slow build.

    tools/tsan sets YCXX_TEST_TIMEOUT_SCALE (tests/timeout-scale). A daemon that exits idle while
    the test is still working between requests makes the next request meet a different daemon
    (#3743).
    """
    try:
        scale = float(os.environ.get('YCXX_TEST_TIMEOUT_SCALE') or 1)
    except ValueError:
        scale = 1.0
    return str(int(seconds * max(scale, 1.0)))
