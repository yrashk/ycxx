"""Exercise concurrent supervisor runs with double-forked, detached descendants."""

from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time


FIXTURE = """
import os
from pathlib import Path
import signal
import sys
import time

path, result = sys.argv[1:]
if os.fork() == 0:
    os.setsid()
    if os.fork() != 0:
        os._exit(0)
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    Path(path).write_text(str(os.getpid()) + '\\n')
    if result != 'reap-live':
        time.sleep(60)
    os._exit(0)
os.wait()
while not Path(path).exists():
    time.sleep(0.01)
if result == 'interrupt':
    try:
        time.sleep(60)
    except KeyboardInterrupt:
        os._exit(130)
elif result == 'reap-live':
    deadline = time.monotonic() + 2
    while True:
        pid = Path(path).read_text()
        if pid.endswith('\\n') and not Path('/proc', pid.strip()).exists():
            break
        assert time.monotonic() < deadline, 'daemon still has a process entry'
        time.sleep(0.01)
elif result == 'sigpipe':
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    os.kill(os.getpid(), signal.SIGPIPE)
else:
    sys.exit(int(result))
"""


def run_case(path, result, expected):
    supervisor = Path(__file__).with_name('supervise.py')
    command = [sys.executable, str(supervisor), sys.executable, '-c', FIXTURE, str(path), result]
    with subprocess.Popen(command) as process:
        try:
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                if path.exists():
                    value = path.read_text()
                    if value.endswith('\n'):
                        break
                time.sleep(0.01)
            else:
                raise AssertionError(f'{result}: detached fixture did not start')
            pid = int(value)
            if result == 'interrupt':
                process.send_signal(signal.SIGTERM)
            assert process.wait(timeout=22) == expected, (result, process.returncode)
            assert not Path(f'/proc/{pid}').exists(), (result, pid)
        finally:
            if process.poll() is None:
                process.terminate()


def main():
    cases = [('0', 0), ('7', 7), ('sigpipe', -signal.SIGPIPE),
             ('interrupt', -signal.SIGTERM), ('reap-live', 0)]
    with tempfile.TemporaryDirectory(prefix='ycxx-reaper-') as directory, ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(run_case, Path(directory) / str(i), *case)
                for i, case in enumerate(cases * 2)]
        for job in jobs:
            job.result()


if __name__ == '__main__':
    main()
