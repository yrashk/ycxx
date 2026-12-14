#!/usr/bin/env python3
"""Daemon versus in-process (daemon design §8.2): `ycxx cxx` through a private daemon must give
the same stdout, stderr, exit status and output bytes as under YCXX_NO_DAEMON=1.

    tests/daemon/compare.py <ycxx> <tests/own> [--all]

Covered:
- every test of tests/own/slice and tests/own/smoke, and a sample of every other suite of tests/own
  (all of them with --all, about two minutes), linked, with -c, -fsyntax-only and -E;
- the same argument vector from two working directories with different local headers;
- an edit between two requests (the watcher), with the answer equal to a cold compile;
- generated preprocessing markers and file macro literals for unusual source names across header edits;
- fallback: an unusable runtime directory runs in-process with the same output;
- a daemon killed between requests leaves a stale socket; the next client starts a new one.

The in-process side runs on one thread and the daemon on eight under a chaos seed (§8.2), so every
comparison of a link, -c or -fsyntax-only is also one of 1 and N threads (DECISIONS §4); -E runs
no engine work.

The client restarts a daemon that died and asks again (§7.2), which would hide a crash: until the
daemon is killed on purpose, one daemon (one pid) must answer every request.

The daemon runs on a private, short YCXX_RUNTIME_DIR and is shut down at the end. #98 owns the
rest of the β daemon tests (tests/daemon: edits during a build, a killed client, a killed daemon
mid-request, the cache across restarts; .incr through the daemon).
"""
import hashlib, os, shutil, signal, subprocess, sys, tempfile, time
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from itertools import islice
from pathlib import Path

from runtime_dir import idle_exit, runtime_root

failures = []

# Divergences known to come from a bug with its own issue: test -> (issue, the fields that may
# differ). Everything else of that test is still compared; a known test whose fields all agree
# fails the run (remove the entry). The sample and its order are fixed, so these are
# deterministic.
KNOWN = {}
known_seen = set()


# Compared in every run, sampled or not: the deepest recursion of tests/own, which a daemon thread
# with a smaller stack than the in-process main thread's did not survive (#178).
ALWAYS = {'templates/f1-review-nesting-limit.reject.cpp', 'templates/c2-review-nesting-limit.reject.cpp'}


def sampled(test):
    """Whether a test of a sampled suite is in the default run: by a hash of its own name, so
    adding a test elsewhere neither moves another test in or out nor changes their order."""
    return int(hashlib.sha256(test.encode()).hexdigest(), 16) % 8 == 0


def fail(what):
    failures.append(what)
    print(f'FAILED: {what}', file=sys.stderr)


def run(ycxx, args, cwd, env):
    p = subprocess.run([ycxx, 'cxx', *args], cwd=cwd, env=env, capture_output=True, timeout=300)
    return p.returncode, p.stdout, p.stderr


def outputs(d):
    return {f.name: f.read_bytes() for f in sorted(Path(d).iterdir()) if f.is_file()}


def compile_case(ycxx, source, args, env):
    """Runs one side of a comparison with a fresh copy of the source and its inputs."""
    d = Path(tempfile.mkdtemp(prefix='ycxx-cmp-'))
    try:
        shutil.copy(source, d / source.name)
        inputs = source.parent / 'inputs'
        if inputs.is_dir():
            shutil.copytree(inputs, d / 'inputs')
        before = set(outputs(d))
        code, out, err = run(ycxx, args, d, env)
        return code, out, err, {k: v for k, v in outputs(d).items() if k not in before}
    finally:
        shutil.rmtree(d, ignore_errors=True)


def compare(name, reference, daemon):
    (c0, o0, e0, f0), (c1, o1, e1, f1) = reference, daemon
    test = name.split(' ')[0]
    issue, allowed = KNOWN.get(test, (None, ()))
    for what, a, b in (('exit status', c0, c1), ('stdout', o0, o1), ('stderr', e0, e1), ('outputs', f0, f1)):
        if a != b:
            if what in allowed:
                known_seen.add(test)
                print(f'known divergence ({issue}): {name}: {what}')
                continue
            fail(f'{name}: {what} differs between in-process and the daemon:\n  in-process: {a!r:.300}\n  daemon:     {b!r:.300}')


def compare_preprocess_marker_names(ycxx, scope, cold, daemon):
    work = scope / 'preprocess-marker-names'
    work.mkdir()
    # Both pinned peers preserve ordinary spaces and escape the quote, backslash
    # and actual newline. The literal backslash before 'n' stays distinct.
    for name, shown in (('plain space', b'plain space'),
                        ('quote" slash\\n line\nname', br'quote\" slash\\n line\nname')):
        directory = work / name
        directory.mkdir()
        (directory / 'source.cpp').write_text(
            'int first = __LINE__;\n#include "payload.h"\nint resumed = __LINE__;\n')
        operand = f'./{name}/./source.cpp'
        source_marker = b'./' + shown + b'/./source.cpp'
        header_marker = b'./' + shown + b'/./payload.h'
        for header_line in (1, 2, 1):
            (directory / 'payload.h').write_text('\n' * (header_line - 1) + 'int included = __LINE__;\n')
            expected = (b'# 1 "%s"\nint first = 1;\n'
                        b'# %d "%s"\nint included = %d;\n'
                        b'# 3 "%s"\nint resumed = 3;\n') % (
                            source_marker, header_line, header_marker, header_line, source_marker)
            args = ['-E', '-nostdinc', operand]
            for label, env in (('cold', cold), ('resident', daemon)):
                got = run(ycxx, args, work, env)
                if got != (0, expected, b''):
                    fail(f'{label} preprocessing markers for {operand!r}, header line {header_line}: '
                         f'{got!r} != {(0, expected, b"")!r}')


def compare_file_macro_names(ycxx, scope, cold, daemon):
    work = scope / 'file-macro-names'
    work.mkdir()

    def byte_assertions(filename):
        # Compare decoded char values against the authored name, without using a
        # second spelling of the generated string to compute the expected bytes.
        data = os.fsencode(filename)
        lines = [f'static_assert(sizeof(__FILE__) == {len(data) + 1});']
        lines += [f'static_assert(static_cast<unsigned char>(__FILE__[{i}]) == {value});'
                  for i, value in enumerate(data + b'\0')]
        return '\n'.join(lines) + '\n'

    for name, shown in (
        ('plain space', b'plain space'),
        ('quote" slash\\n line\n7 return\r8 tab\t9 esc\x1b7',
         br'quote\" slash\\n line\n7 return\0158 tab\t9 esc\0337'),
    ):
        directory = work / name
        directory.mkdir()
        source = directory / 'source.cpp'
        header = directory / 'payload.h'
        operand = f'./{name}/./source.cpp'
        included = f'./{name}/./payload.h'
        root_literal = b'"./' + shown + b'/./source.cpp"'
        header_literal = b'"./' + shown + b'/./payload.h"'

        source.write_text('const char *first = __FILE__;\n#include "payload.h"\nconst char *resumed = __FILE__;\n')
        for line in (1, 3, 1):
            header.write_text('\n' * (line - 1) + 'const char *included = __FILE__;\n')
            expected = (b'# 1 %s\nconst char *first = %s;\n'
                        b'# %d %s\nconst char *included = %s;\n'
                        b'# 3 %s\nconst char *resumed = %s;\n') % (
                            root_literal, root_literal, line, header_literal, header_literal, root_literal, root_literal)
            for label, env in (('cold', cold), ('resident', daemon)):
                got = run(ycxx, ['-E', '-nostdinc', operand], work, env)
                if got != (0, expected, b''):
                    fail(f'{label} __FILE__ for {operand!r}, header line {line}: {got!r} != {(0, expected, b"")!r}')

        source.write_text(byte_assertions(operand) + '#include "payload.h"\n')
        header.write_text(byte_assertions(included))
        for label, env in (('cold', cold), ('resident', daemon)):
            got = run(ycxx, ['-fsyntax-only', '-nostdinc', operand], work, env)
            if got != (0, b'', b''):
                fail(f'{label} could not decode the original __FILE__ bytes for {operand!r}: {got!r}')


def main():
    ycxx, own = os.path.abspath(sys.argv[1]), Path(sys.argv[2]).resolve()
    runtime = tempfile.mkdtemp(prefix='yd', dir=runtime_root('yd'))
    os.chmod(runtime, 0o700)
    base = dict(os.environ)
    for k in ('YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_ROOT', 'YCXX_NO_WATCH', 'YCXX_THREADS', 'YCXX_CHAOS_SEED'):
        base.pop(k, None)
    base['YCXX_RUNTIME_DIR'] = runtime
    base['YCXX_DAEMON_IDLE_EXIT'] = idle_exit(300)
    cache = tempfile.mkdtemp(prefix='ycxx-cache-')
    base['XDG_CACHE_HOME'] = cache  # the persistent cache, once #17 has one
    cold = dict(base, YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    # The daemon takes its pool from the environment of the client that starts it.
    daemon = dict(base, YCXX_DAEMON='require', YCXX_THREADS='8', YCXX_CHAOS_SEED='7')
    # Scratch directories are outside any repository: give them one scope, by marker.
    scope = Path(tempfile.mkdtemp(prefix='ycxx-scope-'))
    (scope / '.ycxx').write_text('')
    tempfile.tempdir = str(scope)

    try:
        pinned = None

        def same_daemon(where):
            """The client restarts a daemon that died and asks again: the pid must not change."""
            nonlocal pinned
            st = subprocess.run([ycxx, 'ctl', 'status'], cwd=scope, env=base, capture_output=True, text=True, timeout=60)
            fields = dict(line.split(': ', 1) for line in st.stdout.splitlines() if ': ' in line)
            pid = fields.get('pid')
            if pid is not None and fields.get('threads') != '8':
                fail(f'{where}: the daemon runs {fields.get("threads")} threads, not the 8 its environment asks')
            if pid is None:
                fail(f'{where}: no daemon answers `ctl status`')
            elif pinned is None:
                pinned = pid
            elif pid != pinned:
                fail(f'{where}: a different daemon answers (pid {pinned}, now {pid}): it died and a client restarted it')

        # 0. One request starts the daemon, whose pid is pinned before anything else runs.
        (scope / 'first.cpp').write_text('int main() { return 0; }\n')
        if run(ycxx, ['-c', 'first.cpp', '-o', 'first.o'], scope, daemon)[0] != 0:
            fail('the first request through the daemon failed')
            return 1
        same_daemon('the first request')

        # The daemon is the default (#139): with neither YCXX_DAEMON nor YCXX_NO_DAEMON, the same
        # daemon answers; YCXX_DAEMON=0 runs in-process.
        plain = dict(base, YCXX_THREADS='8', YCXX_CHAOS_SEED='7')
        r = subprocess.run([ycxx, 'cxx', '-v', '-c', 'first.cpp', '-o', 'first.o'], cwd=scope, env=plain, capture_output=True, timeout=300)
        if r.returncode != 0 or b'answered by daemon' not in r.stderr:
            fail(f'by default ycxx cxx did not go through the daemon: {r.stderr!r:.300}')
        r = subprocess.run([ycxx, 'cxx', '-v', '-c', 'first.cpp', '-o', 'first.o'], cwd=scope, env=dict(plain, YCXX_DAEMON='0'),
                           capture_output=True, timeout=300)
        if r.returncode != 0 or b'answered by daemon' in r.stderr:
            fail(f'YCXX_DAEMON=0 still went through the daemon: {r.stderr!r:.300}')
        same_daemon('the default')

        # 1. The own suites, each test in each action: slice and smoke whole, a fixed eighth of the
        # others (by name hash), or all with --all.
        tests = []
        for sub in sorted(p for p in own.iterdir() if p.is_dir()):
            ts = sorted(sub.glob('*.cpp'))
            whole = sub.name in ('slice', 'smoke') or '--all' in sys.argv
            tests += [t for t in ts if whole or sampled(f'{sub.name}/{t.name}') or f'{sub.name}/{t.name}' in ALWAYS]
        actions = ([], ['-c'], ['-fsyntax-only'], ['-E'])
        cases = ((t, action) for t in tests for action in actions)
        reference_workers = int(os.environ.get('YCXX_COMPARE_WORKERS', str(min(4, max(2, os.cpu_count() or 2)))))
        workers = ThreadPoolExecutor(max_workers=reference_workers)

        def submit(t, action):
            args = [*action, t.name] if action else ['--target=arm64-apple-darwin', t.name, '-o', 'prog']
            name = f'{t.parent.name}/{t.name} {" ".join(action) or "link"}'
            return t, name, args, workers.submit(compile_case, ycxx, t, args, cold)

        # Refill one slot as each reference result is consumed. Only this thread calls the daemon,
        # and both results are consumed in the original order even if a reference finishes early.
        try:
            pending = deque(submit(*case) for case in islice(cases, reference_workers))
            while pending:
                t, name, args, reference = pending.popleft()
                expected = reference.result()
                case = next(cases, None)
                if case is not None:
                    pending.append(submit(*case))
                compare(name, expected, compile_case(ycxx, t, args, daemon))
        finally:
            # Join running references before the outer cleanup removes their scratch directories.
            workers.shutdown(wait=True, cancel_futures=True)

        same_daemon('the own suites')

        # 2. One argument vector, two directories, two different local headers (§5.2): run both
        # through one daemon, each must equal its own cold compile.
        work = Path(tempfile.mkdtemp())
        for sub, value in (('a', 1), ('b', 2)):
            (work / sub).mkdir()
            (work / sub / 'v.h').write_text(f'#define V {value}\n')
            (work / sub / 'm.cpp').write_text('#include "v.h"\nint main() { return V; }\n')
        def build(sub, env, args=('-c', 'm.cpp', '-o', 'm.o')):
            """The answer and the object it wrote."""
            r = run(ycxx, list(args), work / sub, env)
            o = work / sub / 'm.o'
            data = o.read_bytes() if o.exists() else None
            if o.exists():
                o.unlink()
            return r, data
        for sub in ('a', 'b'):
            for args in (['-E', 'm.cpp'], ['-c', 'm.cpp', '-o', 'm.o']):
                want, got = build(sub, cold, args), build(sub, daemon, args)
                if want != got:
                    fail(f'same argv {args} in {sub}/: {got!r:.300} != cold {want!r:.300}')

        # Two unrelated programs that define one class name differently, alternately through one
        # daemon: each keeps its own record of the class (#185).
        for sub, text in (('p', 'struct Pt { int x, y; };\nint main() { Pt p{2, 3}; return p.x + p.y - 5; }\n'),
                          ('q', 'struct Pt { int x; };\nint main() { Pt p{1}; return p.x - 1; }\n')):
            (work / sub).mkdir()
            (work / sub / 'm.cpp').write_text(text)
        for sub in ('p', 'q', 'p', 'q'):
            want, got = build(sub, cold), build(sub, daemon)
            if want != got:
                fail(f'a class of one name in two programs, {sub}/: the daemon\'s object differs from a cold compile')

        same_daemon('two directories')

        compare_preprocess_marker_names(ycxx, scope, cold, daemon)
        same_daemon('preprocessing marker names')

        compare_file_macro_names(ycxx, scope, cold, daemon)
        same_daemon('file macro names')

        # 3. An edit to a header between two identical requests is seen at once (cookie sync,
        # §5.4), in -E and in the object: the engine session kept for an identical request must
        # not answer from cells that recorded only the main file.
        h = work / 'a' / 'v.h'
        for value in (3, 4, 5):
            h.write_text(f'#define V {value}\n')
            want = run(ycxx, ['-E', 'm.cpp'], work / 'a', cold)
            got = run(ycxx, ['-E', 'm.cpp'], work / 'a', daemon)
            if want != got or f'return {value};'.encode() not in got[1]:
                fail(f'edit to V={value}: {got!r:.300} != cold {want!r:.300}')
            want, got = build('a', cold), build('a', daemon)
            if want != got:
                fail(f'edit to V={value}, -c: the daemon\'s object differs from a cold compile')

        # A diagnostic in a header, after an edit that moves only its newlines: the same tokens and
        # offsets, a different line (the position is rendered from the header as an input, #93).
        (work / 'a' / 'w.h').write_text('/* a b */\n#warning x\n')
        (work / 'a' / 'w.cpp').write_text('#include "w.h"\nint main() { return 0; }\n')
        for text in ('/* a b */\n#warning x\n', '/* a\nb */\n#warning x\n', '/* a b */\n#warning x\n'):
            (work / 'a' / 'w.h').write_text(text)
            want = run(ycxx, ['-fsyntax-only', 'w.cpp'], work / 'a', cold)
            got = run(ycxx, ['-fsyntax-only', 'w.cpp'], work / 'a', daemon)
            if want != got:
                fail(f'a header diagnostic after a newline-only edit: {got!r:.300} != cold {want!r:.300}')

        # An identical request at an unchanged revision executes nothing (#96's example).
        build('a', daemon)
        build('a', daemon)
        status = subprocess.run([ycxx, 'ctl', 'status'], cwd=work, env=base, capture_output=True, text=True)
        fields = dict(line.split(': ', 1) for line in status.stdout.splitlines() if ': ' in line)
        if fields.get('last_executed') != '0':
            fail(f'a repeated request executed {fields.get("last_executed")} cells')

        status = subprocess.run([ycxx, 'ctl', 'status'], cwd=work, env=base, capture_output=True, text=True)
        fields = dict(line.split(': ', 1) for line in status.stdout.splitlines() if ': ' in line)
        if status.returncode != 0 or int(fields.get('revision', 0)) < 3 or int(fields.get('requests', 0)) == 0:
            fail(f'ctl status after edits: {status.stdout!r:.500} {status.stderr!r:.300}')

        same_daemon('edits')

        # 4. Fallback: a runtime directory that cannot be used runs in-process, silently.
        bad = dict(base, YCXX_DAEMON='1', YCXX_RUNTIME_DIR=str(work / 'a' / 'v.h'))
        if run(ycxx, ['-E', 'm.cpp'], work / 'a', bad) != run(ycxx, ['-E', 'm.cpp'], work / 'a', cold):
            fail('fallback with an unusable runtime directory differs from in-process')
        if run(ycxx, ['-E', 'm.cpp'], work / 'a', dict(bad, YCXX_DAEMON='require'))[0] != 2:
            fail('YCXX_DAEMON=require with an unusable runtime directory is not an error')

        # 5. A daemon killed between requests leaves its socket behind; the next client finds it
        # stale, starts a new daemon, and gets the same answer.
        pid = int(fields.get('pid', 0))
        if pid > 1:  # never kill(-1)
            os.kill(pid, signal.SIGKILL)
            for _ in range(100):
                try:
                    os.kill(pid, 0)
                    time.sleep(0.05)
                except ProcessLookupError:
                    break
            if not Path(fields['socket']).exists():
                fail('the killed daemon left no socket to test with')
            got = run(ycxx, ['-E', 'm.cpp'], work / 'a', daemon)
            if got != run(ycxx, ['-E', 'm.cpp'], work / 'a', cold):
                fail(f'after a killed daemon: {got!r:.300}')
            again = subprocess.run([ycxx, 'ctl', 'status'], cwd=work, env=base, capture_output=True, text=True)
            if f'pid: {pid}\n' in again.stdout or again.returncode != 0:
                fail(f'no new daemon after the old one was killed: {again.stdout!r:.300}')
    finally:
        # Shut the daemon down, and kill it if it lingers (a request stuck in it); after a failure,
        # print the end of its log before the runtime directory goes.
        pid = None
        try:
            st = subprocess.run([ycxx, 'ctl', 'status'], cwd=scope, env=base, capture_output=True, text=True, timeout=30)
            pid = int(dict(line.split(': ', 1) for line in st.stdout.splitlines() if ': ' in line).get('pid', 0))
            subprocess.run([ycxx, 'ctl', 'shutdown'], cwd=scope, env=base, capture_output=True, timeout=30)
        except (subprocess.TimeoutExpired, ValueError):
            pass
        if pid and pid > 1:  # never kill(-1)
            for _ in range(100):
                try:
                    os.kill(pid, 0)
                    time.sleep(0.05)
                except ProcessLookupError:
                    break
            else:
                os.kill(pid, signal.SIGKILL)
        if failures:
            for log in Path(runtime).glob('*.log'):
                print(f'--- the daemon\'s log ({log.name}), last lines:', file=sys.stderr)
                print('\n'.join(log.read_text(errors='replace').splitlines()[-40:]), file=sys.stderr)
        shutil.rmtree(scope, ignore_errors=True)
        shutil.rmtree(runtime, ignore_errors=True)
        shutil.rmtree(cache, ignore_errors=True)

    for test in KNOWN:
        if test not in known_seen and any(t.parent.name + '/' + t.name == test for t in tests):
            fail(f'{test} no longer diverges: remove it from KNOWN ({KNOWN[test]})')
    if failures:
        print(f'daemon.compare: {len(failures)} failure(s)', file=sys.stderr)
        return 1
    print(f'daemon.compare: {len(tests)} tests x 4 actions, two directories, edits, fallback and a killed daemon: '
          'identical, from one daemon until it was killed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
