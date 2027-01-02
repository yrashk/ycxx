"""Command transcripts, in libycxx's format (deps/libycxx/tests/ycxxlit/transcript.py).

Every command a test runs is recorded, whether the test passes or not, as

    $ <the command, quoted for a shell>
    [<step>: exit <status>, <seconds>s]
    <what it printed>

and every check the driver makes as `[check: ...]` lines, so that a passing test shows exactly
how it was run and what it was compared with, and a failing one can be rerun by hand.
"""
from contextlib import ExitStack, nullcontext
import hashlib, os, select, selectors, shlex, signal, subprocess, threading, time
from dataclasses import dataclass

from .toolchain import first_error

# The process groups of the commands running now. Each command gets its own, so that a timeout
# kills the whole tree (g++ runs cc1plus and as); Ctrl-C reaches them through kill_all().
# After kill_all() no new command starts.
_live, _lock = set(), threading.Lock()
_stopping = False


def _killpg(pid):
    try:
        os.killpg(pid, signal.SIGKILL)
    except OSError:
        pass


def kill_all():
    global _stopping
    with _lock:
        _stopping = True
        for pid in list(_live):
            _killpg(pid)


# External C suite compilers, linkers and FileCheck. A separate quota
# for each stream keeps diagnostics independent of preprocessor output.
C_SUITE_STREAM_LIMIT = 1 << 20


@dataclass
class Run:
    status: int | None  # None: timed out
    stdout: str
    stderr: str
    secs: float
    combined: bytes = b''
    lifecycle_error: bool = False
    output_limit: bool = False
    snapshot_error: bool = False
    snapshot_sha256: str | None = None

    @property
    def capture_error(self):
        if self.lifecycle_error:
            return 'lifecycle-error'
        if self.output_limit:
            return 'output-limit'
        if self.snapshot_error:
            return 'process-error'
        return None


def _wait_leader(proc, deadline, timeout):
    """Observe exit without releasing the group leader's PID."""
    if hasattr(os, 'waitid') and hasattr(os, 'WNOWAIT'):
        delay = .001
        while not os.waitid(os.P_PID, proc.pid, os.WEXITED | os.WNOHANG | os.WNOWAIT):
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise subprocess.TimeoutExpired(proc.args, timeout)
            time.sleep(min(delay, remaining))
            delay = min(delay * 2, .05)
    else:  # Darwin Python does not expose waitid.
        with select.kqueue() as queue:
            event = select.kevent(proc.pid, filter=select.KQ_FILTER_PROC, flags=select.KQ_EV_ADD,
                                  fflags=select.KQ_NOTE_EXIT)
            try:
                events = queue.control([event], 1, max(0, deadline - time.monotonic()))
            except ProcessLookupError:  # exited before registration
                return
            if not events:
                raise subprocess.TimeoutExpired(proc.args, timeout)


def _group_has_children(leader):
    # A process can close both output descriptors before forking. Check
    # after the leader exits, while the group ID still belongs to this run.
    if hasattr(select, 'kqueue'):
        listing = subprocess.check_output(['/bin/ps', '-ax', '-o', 'pid=,pgid='],
                                          env={'LC_ALL': 'C'}, timeout=5)
        return any(int(group) == leader and int(pid) != leader
                   for pid, group in (line.split() for line in listing.splitlines()))
    with os.scandir('/proc') as entries:
        for entry in entries:
            if entry.name.isdecimal() and (pid := int(entry.name)) != leader:
                try:
                    if os.getpgid(pid) == leader:
                        return True
                except ProcessLookupError:
                    continue
    return False


def _bounded_output(proc, timeout, limit):
    """Stop at the first excess byte, including for a nonterminating writer."""
    deadline = time.monotonic() + timeout
    stdout, stderr = bytearray(), bytearray()
    owned = True
    try:
        with ExitStack() as pipes:
            ready = pipes.enter_context(selectors.DefaultSelector())
            for stream, data in ((proc.stdout, stdout), (proc.stderr, stderr)):
                if stream is not None:  # stderr can be merged at spawn.
                    ready.register(pipes.enter_context(stream), selectors.EVENT_READ, data)
            while ready.get_map():
                remaining = deadline - time.monotonic()
                if remaining <= 0 or not (events := ready.select(remaining)):
                    raise subprocess.TimeoutExpired(proc.args, timeout)
                for key, _ in events:
                    data = key.data
                    chunk = os.read(key.fd, min(65536, limit + 1 - len(data)))
                    if not chunk:
                        ready.unregister(key.fd)
                        continue
                    data.extend(chunk)
                    if len(data) > limit:
                        return bytes(stdout), bytes(stderr), False
        try:
            _wait_leader(proc, deadline, timeout)
        except ChildProcessError:
            # A competing reaper invalidated the numeric group ID.
            owned = False
            raise
        return bytes(stdout), bytes(stderr), _group_has_children(proc.pid)
    finally:
        # Own teardown on success, excess output, timeout and cancellation.
        # Never signal a group after reaping its leader. The isolated outer
        # runner remains responsible for processes that leave the group.
        with _lock:
            _live.discard(proc.pid)
            if owned:
                _killpg(proc.pid)
        if owned:
            proc.wait()


class Transcript:
    def __init__(self, diagnostic_compiler=None, *, split_limit=None):
        if split_limit is not None and (not isinstance(split_limit, int) or split_limit < 0):
            raise ValueError('a per-stream byte limit must be a nonnegative integer')
        self.split_limit = split_limit
        self.text = []
        self.steps = []  # "syntax exit 1 0.04s", for the one-line summaries
        self.diagnostic_compiler = diagnostic_compiler
        self.c23_invocations = []
        self.first_error = None

    def note(self, line):
        self.text.append(line.rstrip('\n') + '\n')

    def check(self, what):
        self.note(f'[check: {what}]')

    def run(self, step, cmd, *, cwd=None, timeout=60, env=None, stdout_to=None, combined_limit=None,
            raw_stdout_to=None):
        """Runs cmd and records it. With stdout_to (a path), stdout is written there and only its
        size is recorded (preprocessed output can be large); the Run still carries it.
        raw_stdout_to streams unmodified bytes to a path and leaves Run.stdout empty.
        With split_limit, keep separate pipes and stop at the first excess byte on either.
        An explicit combined_limit instead merges both streams with its own byte budget.
        """
        # Group teardown relies on the leader remaining waitable until
        # we release it. Explicit SIG_IGN lets the kernel reap it early.
        limit = combined_limit if combined_limit is not None else self.split_limit
        bounded = limit is not None
        if bounded and signal.getsignal(signal.SIGCHLD) == signal.SIG_IGN:
            raise RuntimeError('bounded execution requires waitable children (SIGCHLD is ignored)')
        t0 = time.monotonic()
        loc = f'(cd {shlex.quote(str(cwd))} && ' if cwd else ''
        self.note(f'$ {loc}{shlex.join(str(c) for c in cmd)}{")" if cwd else ""}')
        if _stopping:
            self.note(f'[{step}: not run: interrupted]')
            return Run(None, '', '', 0.0)
        if raw_stdout_to is not None and (combined_limit is not None or stdout_to is not None):
            raise ValueError('raw stdout requires a separate output file')
        try:
            with (open(raw_stdout_to, 'wb') if raw_stdout_to is not None and not bounded
                  else nullcontext(subprocess.PIPE)) as out:
                proc = subprocess.Popen([str(c) for c in cmd], cwd=cwd,
                                        stdin=subprocess.DEVNULL if bounded else None,
                                        stdout=out,
                                        stderr=subprocess.PIPE if combined_limit is None else subprocess.STDOUT,
                                        text=not bounded, errors=None if bounded else 'replace',
                                        env=env, start_new_session=True)
        except OSError as e:  # not found, not executable
            self.note(f'[{step}: exit 127, 0.00s]\n{e}')
            self.steps.append(f'{step} exit 127')
            return Run(127, '', str(e), 0.0)
        with _lock:
            _live.add(proc.pid)
            if _stopping:  # interrupted between the check and Popen
                _killpg(proc.pid)
        combined = b''
        lifecycle_error = output_limit = snapshot_error = False
        snapshot_sha256 = None
        stdout = stderr = ''
        try:
            if not bounded:
                stdout, stderr = proc.communicate(timeout=timeout)
            else:
                out_bytes, err_bytes, lifecycle_error = _bounded_output(proc, timeout, limit)
                if combined_limit is not None:
                    combined = out_bytes
                else:
                    output_limit = max(len(out_bytes), len(err_bytes)) > limit
                    if output_limit:
                        self.note(f'[check: output exceeded {limit} bytes on a separate stream]')
                    if raw_stdout_to is not None:
                        # FileCheck needs exact bytes. Never expose an unbounded
                        # file descriptor or follow a path created by the child.
                        try:
                            with open(raw_stdout_to, 'xb') as raw:
                                raw.write(out_bytes)
                        except OSError as error:
                            snapshot_error = True
                            self.note(f'[{step}: cannot save stdout snapshot: {error}]')
                        else:
                            snapshot_sha256 = hashlib.sha256(out_bytes).hexdigest()
                    else:
                        stdout = out_bytes.decode(errors='replace')
                    stderr = err_bytes.decode(errors='replace')
                if lifecycle_error:
                    self.note('[check: process group outlived its leader]')
        except subprocess.TimeoutExpired:
            if not bounded:
                _killpg(proc.pid)
                stdout, _ = proc.communicate()
            self.note(f'[{step}: TIMEOUT after {timeout}s]')
            self.steps.append(f'{step} TIMEOUT')
            return Run(None, stdout or '', '', time.monotonic() - t0)
        finally:
            if not bounded:
                with _lock:
                    _live.discard(proc.pid)
        p = subprocess.CompletedProcess(proc.args, proc.returncode, stdout or '', stderr or '')
        secs = time.monotonic() - t0
        if p.args[0] == self.diagnostic_compiler and '-std=c23' in p.args:
            self.c23_invocations.append([str(arg) for arg in p.args if str(arg).startswith('-fcompat=')])
        if self.first_error is None and p.returncode == 1 and p.args[0] == self.diagnostic_compiler:
            self.first_error = first_error(p.stderr) or first_error(p.stdout)
        self.note(f'[{step}: exit {p.returncode}, {secs:.2f}s]')
        self.steps.append(f'{step} exit {p.returncode} {secs:.2f}s')
        if raw_stdout_to is not None:
            if not snapshot_error:
                size = len(out_bytes) if bounded else os.path.getsize(raw_stdout_to)
                self.note(f'(stdout: {size} bytes in {os.path.relpath(raw_stdout_to)})')
        elif stdout_to:
            with open(stdout_to, 'w', encoding='utf-8') as f:
                f.write(p.stdout)
            self.note(f'(stdout: {p.stdout.count(chr(10))} lines in {os.path.relpath(stdout_to)})')
        elif p.stdout:
            self.text.append(p.stdout if p.stdout.endswith('\n') else p.stdout + '\n')
        if p.stderr:
            self.text.append(p.stderr if p.stderr.endswith('\n') else p.stderr + '\n')
        return Run(p.returncode, p.stdout, p.stderr, secs, combined, lifecycle_error, output_limit,
                   snapshot_error, snapshot_sha256)

    def output(self):
        return ''.join(self.text)
