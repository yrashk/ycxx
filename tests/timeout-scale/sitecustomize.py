"""Longer subprocess timeouts for the tests in a slow build (#3743).

Python imports this module at startup when its directory is on PYTHONPATH. tools/tsan puts it
there and sets YCXX_TEST_TIMEOUT_SCALE. Under ThreadSanitizer a Debug ycxx compiles a unit that
includes <string> in about two minutes, over the 60 s and 120 s the tests give it. Every timeout
given to subprocess (run, call, check_output, communicate, wait) is multiplied by the scale. That
covers the Python tests and the tools they start, such as tools/header-sweep, since child
processes inherit the environment. Deadlines a test computes itself are not covered.
"""
import os
import subprocess
import threading

try:
    _scale = float(os.environ.get('YCXX_TEST_TIMEOUT_SCALE') or 1)
except ValueError:
    _scale = 1.0

if _scale > 1:
    _inner = threading.local()
    _communicate = subprocess.Popen.communicate
    _wait = subprocess.Popen.wait

    def _scaled(timeout):
        return timeout * _scale if timeout is not None and not getattr(_inner, 'active', False) else timeout

    def communicate(self, input=None, timeout=None):
        timeout = _scaled(timeout)
        # communicate waits for the process with what is left of its own, already scaled, timeout.
        _inner.active = True
        try:
            return _communicate(self, input, timeout)
        finally:
            _inner.active = False

    def wait(self, timeout=None):
        return _wait(self, _scaled(timeout))

    subprocess.Popen.communicate = communicate
    subprocess.Popen.wait = wait
