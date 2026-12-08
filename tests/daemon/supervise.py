"""Run a Linux test as a child subreaper, including detached daemon descendants."""

import ctypes
import os
from pathlib import Path
import signal
import subprocess
import sys
import time


def signal_children(sig, signaled):
    # procfs supplies candidates. Only signal direct children confirmed by the kernel.
    # We are single-threaded and keep each child waitable until after sending the signal.
    # The per-thread children file is optional in Linux kernel builds.
    for entry in Path('/proc').iterdir():
        if not entry.name.isdecimal():
            continue
        pid = int(entry.name)
        if pid in signaled:
            continue
        try:
            os.waitid(os.P_PID, pid, os.WEXITED | os.WNOHANG | os.WNOWAIT)
            os.kill(pid, sig)
            signaled.add(pid)
        except (ChildProcessError, ProcessLookupError):
            continue


def drain():
    deadline = time.monotonic() + 1
    terminating = set()
    killing = set()
    while True:
        try:
            pid, _ = os.waitpid(-1, os.WNOHANG)
        except ChildProcessError:
            return
        if pid:
            terminating.discard(pid)
            killing.discard(pid)
        else:
            if time.monotonic() < deadline:
                signal_children(signal.SIGTERM, terminating)
            else:
                signal_children(signal.SIGKILL, killing)
            time.sleep(0.02)


def supervise(command):
    status = Path('/proc/self/status').read_text().splitlines()
    namespace_pids = next((line.split()[1:] for line in status if line.startswith('NSpid:')), [])
    if namespace_pids != [str(os.getpid())]:
        raise RuntimeError('test supervisor needs procfs mounted in its PID namespace')
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.prctl(36, 1, 0, 0, 0) != 0:  # PR_SET_CHILD_SUBREAPER
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error))

    interrupted = None

    def interrupt(sig, _frame):
        nonlocal interrupted
        if interrupted is None:
            interrupted = sig

    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, interrupt)

    # Keep terminal Ctrl-C on the supervisor side so it forwards exactly one interrupt.
    primary = subprocess.Popen(command, start_new_session=True)
    shutdown_deadline = None
    try:
        while primary.poll() is None:
            if interrupted is not None:
                if shutdown_deadline is None:
                    # Python test runners handle SIGINT and run their shutdown handlers.
                    try:
                        os.killpg(primary.pid, signal.SIGINT)
                    except ProcessLookupError:
                        pass
                    shutdown_deadline = time.monotonic() + 17
                elif time.monotonic() >= shutdown_deadline:
                    primary.kill()
            # Keep the primary wait status with Popen, but collect exited daemons
            # immediately so tests waiting for a daemon PID to disappear can proceed.
            child = os.waitid(os.P_ALL, 0, os.WEXITED | os.WNOHANG | os.WNOWAIT)
            if child is None:
                time.sleep(0.02)
            elif child.si_pid != primary.pid:
                os.waitpid(child.si_pid, 0)
    finally:
        drain()
    if interrupted is not None:
        return -interrupted
    return primary.returncode


def main():
    try:
        status = supervise(sys.argv[1:])
    except (OSError, RuntimeError) as error:
        sys.exit(f'test supervisor: {error}')
    if status < 0:
        sig = -status
        if sig not in (signal.SIGKILL, signal.SIGSTOP):
            signal.signal(sig, signal.SIG_DFL)
        os.kill(os.getpid(), sig)
    sys.exit(status)


if __name__ == '__main__':
    main()
