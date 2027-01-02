"""tools/test: ycxx's single test driver (DECISIONS §5.5, §9). Usage: tools/test --help."""
import argparse, concurrent.futures as cf, os, platform, re, shlex, shutil, subprocess, sys, time
import traceback
from pathlib import Path

from . import discover, kinds, report, state, toolchain, transcript

REPO = Path(__file__).resolve().parents[2]
TESTS = REPO / 'tests'
STAGES = ('policy', 'build', 'affected-unit', 'unit', 'failed', 'affected', 'core', 'daemon', 'wider', 'rest')
TEST_STAGES = ('failed', 'affected', 'core', 'wider', 'rest')
TIERS = {
    'quick': ('policy', 'build', 'affected-unit', 'failed', 'affected'),
    'fast': ('policy', 'build', 'unit', 'failed', 'affected', 'core'),
    'pr': ('policy', 'build', 'unit', 'failed', 'affected', 'core', 'daemon', 'wider'),
    'main': STAGES,
    'nightly': STAGES,
}
GOOD = {'PASS', 'XFAIL'}
EXIT_OK, EXIT_FAIL, EXIT_USAGE, EXIT_INTERNAL, EXIT_INTERRUPTED = 0, 1, 2, 3, 130

HELP = """\
ycxx's test driver: runs the stages of the fail-fast pyramid (DECISIONS §9.2), shows each
command and live progress, lists every test as it finishes with the steps it ran, and writes
build/test-logs/report.html (every test with its transcript, passing ones too; copy buttons for
a person or an agent), report.md, report.tsv and report.json. docs/TESTING.md has the details.

  tools/test                     every stage, without stopping between them
  tools/test --quick             inner-loop check: policy build affected-unit failed affected
  tools/test --fast              what a session runs before pushing:
                                 policy build unit failed affected core, stopping on first failure
  tools/test --tier pr           a CI tier, stopping at the first failing stage
  tools/test core own/smoke      stages and path filters, in any order
  tools/test --openmp-arb DIR    report on the pinned OpenMP ARB examples with ycxx, Clang and GCC
  tools/test --openmp-vv DIR     report on host cases in the pinned OpenMP VV suite
  tools/test --target aarch64-unknown-linux-gnu --sysroot DIR --emulator 'qemu-aarch64 -L DIR' core
                                 the suites for another target, its programs run by an emulator
  tools/test --target wasm32-wasip1 --sysroot DIR --emulator wasmtime own/smoke
  tools/test --target wasm64-wasip1 --emulator wasmtime own/smoke

stages, in order:
  policy         the driver's self-test, then tools/check-policy if it exists
  build          tools/build if it exists (builds + -L smoke CTests)
  affected-unit  CTests whose area label matches files changed since --base
  unit           CTest unit suite (ctest -L unit)
  failed         tests that failed in the last run of this branch (of main for a new branch)
  affected       tests affected by the change since --base
  core           the core oracles: tests/draft, tests/own and tests/wg14
  daemon         CTest daemon suite (ctest -L daemon: compatibility, compare, project_build)
  wider          differential and incremental suites: tests/diff, tests/incremental
  rest           every other suite
A test runs in the first stage that selects it.

exit status: 0 all passed (XFAIL, and UNSUPPORTED unless --no-unsupported); 1 a test or stage failed; 2 usage or
configuration error; 3 internal driver error; 130 interrupted (Ctrl-C).
"""


def parse_args(argv):
    p = argparse.ArgumentParser(prog='tools/test', description=HELP, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('what', nargs='*', help='stages and test path filters (prefixes of test ids or paths)')
    p.add_argument('--quick', action='store_true',
                   help='inner-loop tier: policy build affected-unit failed affected (stops on first failure)')
    p.add_argument('--fast', action='store_true', help='the PR tier\'s first stages, stopping at the first failure')
    p.add_argument('--tier', choices=('pr', 'main', 'nightly'), help='a CI tier (stops at the first failing stage)')
    p.add_argument('-x', '--fail-fast', action='store_true', help='stop after the first stage with a failure')
    p.add_argument('--max-failures', type=int, default=None,
                   help='stop a test stage after N failures (0 = unlimited; default 10 with --fast)')
    p.add_argument('--skip-xfail', action='store_true',
                   help='skip tests already marked XFAIL for the compiler under test')
    p.add_argument('--daemon', action='store_true',
                   help='run ycxx tests through a private ephemeral daemon instead of cold processes')
    p.add_argument('--failed-first', action='store_true', help='add the failed stage if the stages chosen lack it')
    p.add_argument('--only-failed', action='store_true', help='run only the tests that failed last time')
    p.add_argument('--cxx', default=os.environ.get('YCXX_TEST_CXX', 'ycxx'), choices=('ycxx', 'clang', 'gcc'),
                   help='the compiler under test (default ycxx; clang and gcc check the tests themselves)')
    p.add_argument('--target', default=os.environ.get('YCXX_TEST_TARGET'),
                   help='compile for this target (ycxx and Clang get --target=); its host name '
                        '(linux-arm64 for aarch64-unknown-linux-gnu) selects ycxx.txt\'s features and ycxx.xfail\'s rows')
    p.add_argument('--sysroot', default=os.environ.get('YCXX_TEST_SYSROOT'),
                   help='the target\'s root file system (ycxx and Clang get --sysroot=)')
    p.add_argument('--emulator', default=os.environ.get('YCXX_TEST_EMULATOR', ''),
                   help='the command that runs a cross target\'s programs, such as \'qemu-aarch64 -L SYSROOT\' or \'wasmtime\'')
    p.add_argument('--oracle', default='clang', choices=toolchain.ORACLES, help='default oracle of -E tests')
    p.add_argument('--require-oracles', action='store_true', help='a missing oracle is an error, not UNSUPPORTED')
    p.add_argument('--no-unsupported', action='store_true',
                   help='an UNSUPPORTED test, or a selection that runs no test, fails the run')
    p.add_argument('--shard', help='I/N: run the I-th of N shards, split by recorded duration')
    p.add_argument('--state', help='fail-fast state directory (default build/test-state, '
                                   'build/test-state-<target host> for a cross --target)')
    p.add_argument('--branch', help='branch whose last failures to use and update (default: from CI or git)')
    p.add_argument('--base', help='revision the affected stage compares with (default: merge-base with origin/main)')
    p.add_argument('--no-state', action='store_true', help='do not update the state')
    p.add_argument('--merge-state', nargs='+', metavar='DIR', help='merge shard state DIRs into --state, then exit')
    p.add_argument('--list', action='store_true', help='list the selected tests by stage, with durations, and exit')
    external_openmp = p.add_mutually_exclusive_group()
    external_openmp.add_argument('--openmp-arb', type=Path, metavar='DIR',
                                help='probe the pinned OpenMP 6.1 ARB examples in an external source directory')
    external_openmp.add_argument('--openmp-vv', type=Path, metavar='DIR',
                                help='probe host cases in the pinned OpenMP VV source directory')
    p.add_argument('--openmp-baseline', type=Path, metavar='REPORT',
                   help='fail an external OpenMP run if a previously passing ycxx case regresses')
    p.add_argument('--openmp-case', action='append', default=[], metavar='PATH',
                   help='select an exact suite-relative OpenMP case path (repeatable)')
    p.add_argument('--c23-gate', action='store_true', help='select standalone C23 expectations and verify compiler lifecycle')
    p.add_argument('--c23-compat', action='append', choices=('spec', 'gcc', 'clang'),
                   help='select a YCXX compatibility profile for standalone C23 cases')
    p.add_argument('--openmp-compat', choices=('spec', 'gcc', 'clang'),
                   help='select ycxx compatibility mode for external OpenMP cases (default: spec)')
    p.add_argument('--openmp-thread-limit', type=int, metavar='N',
                   help='use an explicit worker cap for ycxx and the external OpenMP oracles')
    p.add_argument('--openmp-vv-host-probes', action='store_true',
                   help='include VV host cases with an offload logging probe, with offload disabled')
    p.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 4)
    p.add_argument('--timeout', type=int, default=60, help='seconds per command (TIMEOUT: overrides)')
    p.add_argument('-v', '--verbose', action='store_true', help='print every test\'s transcript')
    p.add_argument('-q', '--quiet', action='store_true', help='list only tests that did not pass')
    args = p.parse_args(argv)
    if args.c23_gate and not args.c23_compat:
        p.error('--c23-gate requires --c23-compat')
    if args.c23_compat:
        if len(args.c23_compat) != 1:
            p.error('--c23-compat may be specified only once')
        args.c23_compat = args.c23_compat[0]
    return args


# --- terminal ---------------------------------------------------------------------------------

class UI:
    def __init__(self):
        mode = os.environ.get('YCXX_COLOR', 'auto')
        on = mode == 'always' or (mode == 'auto' and not os.environ.get('NO_COLOR') and (
            sys.stdout.isatty() or os.environ.get('GITHUB_ACTIONS') == 'true' or os.environ.get('FORCE_COLOR')))
        self.tty = sys.stdout.isatty() and os.environ.get('TERM', 'dumb') != 'dumb'
        self.gha = os.environ.get('GITHUB_ACTIONS') == 'true'
        c = lambda code: f'\033[{code}m' if on else ''
        self.red, self.green, self.yellow, self.blue = c(31), c(32), c(33), c(34)
        self.magenta, self.cyan, self.bold, self.dim, self.reset = c(35), c(36), c(1), c(2), c(0)
        utf = 'utf' in (sys.stdout.encoding or '').lower()
        self.sym = dict(ok='✔', fail='✘', skip='⊘', run='▶', info='•') if utf else \
            dict(ok='+', fail='x', skip='-', run='>', info='*')
        self.status_shown = False

    def clear(self):
        if self.status_shown:
            sys.stdout.write('\r\033[K')
            self.status_shown = False

    def line(self, text=''):
        self.clear()
        print(text, flush=True)

    def status(self, text):
        if self.tty:
            cols = shutil.get_terminal_size((100, 20)).columns
            sys.stdout.write('\r\033[K' + text[:cols - 1])
            sys.stdout.flush()
            self.status_shown = True

    def title(self, t): self.line(f'\n{self.bold}{self.magenta}== {t} =={self.reset}')
    def section(self, t): self.line(f'\n{self.bold}{self.blue}{self.sym["run"]} {t}{self.reset}')
    def info(self, k, v=''): self.line(f'  {self.cyan}{self.sym["info"]}{self.reset} {k}' + (f' {self.dim}{v}{self.reset}' if v else ''))
    def ok(self, k, v=''): self.line(f'  {self.green}{self.sym["ok"]}{self.reset} {k}' + (f' {self.dim}{v}{self.reset}' if v else ''))
    def skip(self, k, v=''): self.line(f'  {self.yellow}{self.sym["skip"]} {k}{self.reset}' + (f' {self.dim}{v}{self.reset}' if v else ''))
    def fail(self, k, v=''): self.line(f'  {self.red}{self.bold}{self.sym["fail"]} {k}{self.reset}' + (f' {self.red}{v}{self.reset}' if v else ''))
    def warn(self, k, v=''): self.line(f'  {self.yellow}{self.bold}! {k}{self.reset}' + (f' {self.yellow}{v}{self.reset}' if v else ''))

    def block(self, title, text):
        if self.gha:
            self.line(f'::group::{title}')
            self.line(text.rstrip())
            self.line('::endgroup::')
        else:
            for l in text.rstrip().splitlines():
                self.line(f'    {self.dim}│{self.reset} {l}')


def dur(s):
    s = int(s)
    return f'{s // 60}m{s % 60:02d}s' if s >= 60 else f'{s}s'


# --- stages -----------------------------------------------------------------------------------

def command_stage(ui, name, label, cmd, logs, records):
    """Runs one command of a policy or build stage with its output in build/test-logs/<name>.log."""
    log = logs / f'{name}.log'
    ui.line(f'  {ui.dim}$ {shlex.join(cmd)}{ui.reset}')
    t0 = time.monotonic()
    with open(log, 'w') as f:
        proc = subprocess.Popen(cmd, cwd=REPO, stdout=f, stderr=subprocess.STDOUT)
        spin = '⠋⠙⠹⠸⠼⠴⠦⠧⠇⠏'
        i = 0
        while proc.poll() is None:
            ui.status(f'  {spin[i % len(spin)]} {label} ({dur(time.monotonic() - t0)})')
            i += 1
            time.sleep(0.2)
    secs = time.monotonic() - t0
    if proc.returncode == 0:
        ui.ok(label, f'({dur(secs)})')
        records.append({'name': label, 'status': 'ok', 'secs': secs, 'detail': shlex.join(cmd)})
        return True
    ui.fail(label, f'(exit {proc.returncode}, {dur(secs)})')
    text = log.read_text(errors='replace')
    ui.block(f'{label}: log', '\n'.join(text.splitlines()[-40:]) if not ui.gha else text)
    ui.line(f'    {ui.dim}full log: {log}{ui.reset}')
    records.append({'name': label, 'status': 'FAIL', 'secs': secs, 'detail': f'{shlex.join(cmd)} (log: {log})',
                    'log': text[-20000:]})
    return False


def policy_stage(ui, logs, records):
    ok = command_stage(ui, 'policy-driver-selftest', 'driver self-test (tests/driver/selftest.py)',
                       [sys.executable, '-m', 'unittest', '-q', 'tests.driver.selftest'], logs, records)
    script = REPO / 'tools' / 'check-policy'
    if script.exists():
        ok = command_stage(ui, 'policy', 'policy checks (tools/check-policy)', [str(script)], logs, records) and ok
    else:
        ui.skip('policy checks', '(no tools/check-policy yet: #4)')
        records.append({'name': 'policy checks', 'status': 'skip', 'secs': 0, 'detail': 'no tools/check-policy yet'})
    return ok


def build_stage(ui, logs, records, jobs):
    script = REPO / 'tools' / 'build'
    if not script.exists():
        ui.skip('build', '(no tools/build yet: #4)')
        records.append({'name': 'build', 'status': 'skip', 'secs': 0, 'detail': 'no tools/build yet'})
        return True
    return command_stage(ui, 'build', 'build (tools/build)', [str(script), '-j', str(jobs)], logs, records)


def ctest_stage(ui, name, label_filter, logs, records, jobs):
    build_dir = REPO / (os.environ.get('YCXX_BUILD_DIR') or 'build')
    if not (build_dir / 'CTestTestfile.cmake').is_file():
        ui.skip(name, f'(no CTest configuration in {build_dir})')
        records.append({'name': name, 'status': 'skip', 'secs': 0, 'detail': f'no CTest configuration in {build_dir}'})
        return True
    cmd = ['ctest', '--test-dir', str(build_dir), '-L', label_filter, '--output-on-failure', '-j', str(jobs)]
    return command_stage(ui, f'ctest-{name}', f'{name} (ctest -L {label_filter})', cmd, logs, records)


# --- running tests ----------------------------------------------------------------------------

def summary_error(code, output):
    for prefix in ('FAIL: ', 'UNRESOLVED: ', 'TIMEOUT: ', 'unsupported: ', 'XPASS: ', 'expected to fail: '):
        for l in reversed(output.splitlines()):
            if l.startswith(prefix):
                return l[len(prefix):][:200]
    return ''


def run_tests(ui, args, stage, tests, contexts, results, shown_failures, interrupted, max_failures=0):
    """Runs tests in parallel; returns False on any bad result. Fills results[id]."""
    total, done, counts = len(tests), 0, {}
    t0 = time.monotonic()
    expected = sum(t.expected for t in tests)
    running = {}
    detail_limit = int(os.environ.get('YCXX_FAIL_DETAILS', '10'))
    ok = True
    bad_count = 0
    stopped_early = False
    pool = cf.ThreadPoolExecutor(max_workers=max(1, args.jobs))
    try:
        futs = {}
        for t in tests:
            named_results = {}
            report_details = {}
            f = pool.submit(lambda t=t, named_results=named_results, report_details=report_details:
                            (running.__setitem__(t.id, time.monotonic()),
                             kinds.execute(t, contexts[t.standard], named_results=named_results, report_details=report_details))[1])
            futs[f] = t, named_results, report_details
        pending = set(futs)
        while pending:
            finished, pending = cf.wait(pending, timeout=0.2, return_when=cf.FIRST_COMPLETED)
            for f in finished:
                t, named_results, report_details = futs[f]
                started = running.pop(t.id, time.monotonic())
                secs = time.monotonic() - started
                try:
                    code, output, steps = f.result()
                except Exception:  # a bug in the driver: the test is unresolved, the run goes on
                    code, output, steps = 'UNRESOLVED', 'UNRESOLVED: driver error\n' + traceback.format_exc(), []
                done += 1
                counts[code] = counts.get(code, 0) + 1
                if len(steps) > 4 and not args.c23_gate:  # the transcript has them all
                    steps = steps[:3] + [f'+{len(steps) - 3} more steps']
                err = summary_error(code, output)
                if args.c23_gate and t.id in results:
                    raise ValueError(f'duplicate C23 result: {t.id}')
                results[t.id] = {'name': t.id, 'code': code, 'secs': round(secs, 3), 'steps': steps,
                                 'error': err, 'output': output, 'stage': stage, 'kind': t.kind, 'link': '',
                                 'standard': t.standard,
                                 **report_details}
                if named_results:
                    results[t.id]['checks'] = named_results
                good = code in accepted(args)
                ok = ok and good
                if not good:
                    bad_count += 1
                if not (args.quiet and good):
                    col = ui.green if code in GOOD else ui.yellow if code == 'UNSUPPORTED' else ui.red
                    tail = '; '.join(steps) if code in GOOD else (err or '; '.join(steps))
                    ui.line(f'  {col}{code:<11}{ui.reset} {t.id}  {ui.dim}{tail}{ui.reset}')
                if args.verbose or (not good and shown_failures[0] < detail_limit):
                    if not good:
                        shown_failures[0] += 1
                    ui.block(f'{code}: {t.id}', output)
                if not good and ui.gha:
                    ui.line(f'::error file=tests/{t.id},title={code} {t.id}::{err or code}')
                if max_failures > 0 and bad_count >= max_failures:
                    stopped_early = True
                    break
            if stopped_early:
                for pfut in pending:
                    pfut.cancel()
                pool.shutdown(wait=False, cancel_futures=True)
                transcript.kill_all()
                pool.shutdown(wait=True)
                ui.clear()
                ui.warn(f'stopped after {bad_count} failure(s) (--max-failures {max_failures})',
                        f'{done} of {total} tests finished in {stage}')
                return False
            el = time.monotonic() - t0
            done_exp = sum(x.expected for x in tests if x.id in results)
            pace = min(4.0, max(0.25, el / max(done_exp / max(1, args.jobs), 0.01))) if done_exp else 1.0
            left = (expected - done_exp) / max(1, args.jobs) * pace
            now = time.monotonic()
            slow = max(list(running.items()), key=lambda kv: now - kv[1], default=None)
            ui.status(f'  {ui.cyan}{stage}{ui.reset} {done}/{total} ' +
                      ' '.join(f'{c.lower()} {n}' for c, n in counts.items()) +
                      f' · {dur(el)} · ETA ~{dur(left)}' +
                      (f' · running {slow[0]} ({dur(now - slow[1])})' if slow else ''))
    except KeyboardInterrupt:
        interrupted[0] = True
        pool.shutdown(wait=False, cancel_futures=True)
        transcript.kill_all()  # the commands run in their own process groups
        pool.shutdown(wait=True)
        ui.clear()
        ui.warn('interrupted (Ctrl-C)', f'{done} of {total} tests finished in this stage')
        return False
    pool.shutdown(wait=True)
    ui.clear()
    return ok


def detect_branch(args):
    if args.branch:
        return args.branch
    for v in ('GITHUB_HEAD_REF', 'GITHUB_REF_NAME'):
        if os.environ.get(v):
            return os.environ[v]
    b = state.git(REPO, 'rev-parse', '--abbrev-ref', 'HEAD')
    return b if b and b != 'HEAD' else 'detached'


def accepted(args):
    """The results that do not fail a run: UNSUPPORTED too, unless --no-unsupported."""
    return GOOD if args.no_unsupported else GOOD | {'UNSUPPORTED'}


def main(argv=None):
    try:
        return _main(argv)
    except SystemExit:
        raise
    except Exception:
        traceback.print_exc()
        print('tools/test: internal error (exit 3)', file=sys.stderr)
        return EXIT_INTERNAL


def _is_known_xfail(test, cut, host):
    return bool(kinds.xfail_reason(test, cut.name, host) or cut.xfail.get(test.id))


def _report_compiler(ui, meta, compiler, cut):
    compiler_key = compiler.name if compiler.standard == 'c++26' else f'{compiler.name} ({compiler.standard})'
    label = compiler_key + (' (under test)' if compiler is cut else '')
    if compiler.available:
        meta[compiler_key] = f'{compiler.exe}: {compiler.version}'
        detail = meta[compiler_key]
        if compiler.name == 'ycxx':
            detail += '; features: ' + (' '.join(sorted(compiler.features)) or 'none yet')
        ui.info(label, detail)
    else:
        meta[compiler_key] = f'not found ({compiler.why_missing})'
        ui.warn(label, f'not found: {compiler.why_missing}')


class _PrivateDaemon:
    """Private ephemeral ycxx daemon for a single tools/test --daemon run."""

    def __init__(self, repo):
        from ..daemon.runtime_dir import runtime_root
        import tempfile
        self.repo = repo
        self.runtime = Path(tempfile.mkdtemp(prefix='yt', dir=runtime_root('yt')))
        os.chmod(self.runtime, 0o700)
        self.prev = {k: os.environ.get(k) for k in ('YCXX_DAEMON', 'YCXX_NO_DAEMON', 'YCXX_RUNTIME_DIR', 'YCXX_ROOT', 'YCXX_DAEMON_IDLE_EXIT')}
        os.environ.pop('YCXX_NO_DAEMON', None)
        os.environ['YCXX_DAEMON'] = '1'
        os.environ['YCXX_RUNTIME_DIR'] = str(self.runtime)
        os.environ['YCXX_ROOT'] = str(repo)
        os.environ['YCXX_DAEMON_IDLE_EXIT'] = '120'

    def close(self, exe):
        try:
            if exe:
                subprocess.run([exe, 'ctl', 'shutdown'], cwd=self.repo, capture_output=True, timeout=15)
        except (OSError, subprocess.TimeoutExpired):
            pass
        finally:
            for k, v in self.prev.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
            shutil.rmtree(self.runtime, ignore_errors=True)


def _main(argv):
    args = parse_args(sys.argv[1:] if argv is None else argv)
    use_private_daemon = args.daemon or os.environ.get('YCXX_TEST_DAEMON') == 'private'
    # ycxx runs in-process for every test unless asked otherwise: a daemon is the default for
    # `ycxx cxx` (#139), and a test run must neither depend on nor leave one behind. The daemon's
    # own tests and the .incr suite start private daemons; --daemon starts a private daemon for
    # this run, and YCXX_TEST_DAEMON=1 sends every test through the user's.
    if not use_private_daemon and os.environ.get('YCXX_TEST_DAEMON') != '1':
        os.environ['YCXX_NO_DAEMON'] = '1'
    ui = UI()
    if args.c23_compat and args.cxx != 'ycxx':
        ui.fail('C23 profile', '--c23-compat requires --cxx ycxx')
        return EXIT_USAGE
    if args.openmp_vv_host_probes and not args.openmp_vv:
        ui.fail('OpenMP oracles', '--openmp-vv-host-probes requires --openmp-vv')
        return EXIT_USAGE
    openmp_report_options = (args.openmp_baseline, args.openmp_case, args.openmp_compat,
                             args.openmp_thread_limit is not None)
    if any(openmp_report_options) and not (args.openmp_arb or args.openmp_vv):
        ui.fail('OpenMP oracles', 'OpenMP report options require --openmp-arb or --openmp-vv')
        return EXIT_USAGE
    if args.openmp_arb or args.openmp_vv:
        from . import openmp_oracles
        suite = 'arb' if args.openmp_arb else 'vv'
        label = f'OpenMP {suite.upper()}'
        if args.openmp_thread_limit is not None and not 1 <= args.openmp_thread_limit <= 2**31 - 1:
            ui.fail(label, '--openmp-thread-limit must be a positive 32-bit integer')
            return EXIT_USAGE
        if args.what or args.quick or args.fast or args.tier or args.target or args.sysroot or args.emulator:
            ui.fail(label, 'run the host oracle report separately from test stages and cross targets')
            return EXIT_USAGE
        try:
            compilers = toolchain.discover(REPO)
            if not args.list and args.require_oracles:
                missing = [name for name, compiler in compilers.items() if not compiler.available]
                if missing:
                    ui.fail(label, 'required compilers unavailable: ' + ', '.join(missing))
                    return EXIT_USAGE
            daemon = _PrivateDaemon(REPO) if use_private_daemon and not args.list else None
            try:
                if daemon:
                    os.environ['YCXX_DAEMON'] = 'require'
                regressed = openmp_oracles.run(args.openmp_arb or args.openmp_vv, REPO, compilers, ui,
                                              args.jobs, args.timeout, args.list, suite, args.require_oracles,
                                              args.openmp_baseline, args.openmp_case, args.openmp_compat or 'spec',
                                              args.openmp_vv_host_probes, args.openmp_thread_limit)
            finally:
                if daemon:
                    daemon.close(compilers['ycxx'].exe)
            return EXIT_FAIL if regressed else EXIT_OK
        except (ValueError, OSError) as e:
            ui.fail(label, str(e))
            return EXIT_USAGE
    started = time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())
    t_start = time.monotonic()
    if args.merge_state:
        args.state = args.state or str(REPO / 'build' / 'test-state')
        state.merge(args.state, args.merge_state)
        ui.ok('merged', f'{" ".join(args.merge_state)} into {args.state}')
        return EXIT_OK

    stages = [w for w in args.what if w in STAGES]
    filters = []
    for w in (w for w in args.what if w not in STAGES):
        p = Path(w)
        if p.is_absolute() or p.exists():  # a path: relative to tests/
            p = Path(os.path.relpath(p.resolve(), TESTS))
        filters.append(p.as_posix().removeprefix('tests/').rstrip('/').removeprefix('./'))
    stop_on_fail = args.fail_fast
    if args.quick and (args.fast or args.tier):
        print('tools/test: give only one of --quick, --fast, or --tier', file=sys.stderr)
        return EXIT_USAGE
    tier = 'quick' if args.quick else ('fast' if args.fast else args.tier)
    max_failures = args.max_failures if args.max_failures is not None else (5 if tier == 'quick' else 10 if tier == 'fast' else 0)
    if tier:
        if stages:
            print('tools/test: give stages or a tier, not both', file=sys.stderr)
            return EXIT_USAGE
        stages = list(TIERS[tier])
        stop_on_fail = True
    if args.only_failed:
        stages = ['failed']
    if not stages:
        # Path filters without explicit stages run only test stages (never an accidental rebuild).
        stages = list(TEST_STAGES) if filters else [s for s in STAGES if s != 'affected-unit']
    if args.cxx != 'ycxx' and not any(w in ('build', 'affected-unit', 'unit', 'daemon') for w in args.what):
        stages = [s for s in stages if s not in ('build', 'affected-unit', 'unit', 'daemon')]
    if args.failed_first and 'failed' not in stages:
        stages.insert(next((i for i, s in enumerate(stages) if s in TEST_STAGES), len(stages)), 'failed')
    stages = [s for s in STAGES if s in stages]  # always in pyramid order
    shard = None
    if args.shard:
        m = re.fullmatch(r'(\d+)/(\d+)', args.shard)
        if not m or not 1 <= int(m[1]) <= int(m[2]):
            print(f'tools/test: --shard wants I/N with 1 <= I <= N, not {args.shard}', file=sys.stderr)
            return EXIT_USAGE
        shard = (int(m[1]), int(m[2]))

    # Submodules at their pins before anything runs: a stale deps/libycxx tests the wrong library.
    sync = REPO / 'tools' / 'sync-submodules'
    if sync.exists() and subprocess.run([str(sync)]).returncode != 0:
        return EXIT_FAIL
    raw_emulator = tuple(shlex.split(args.emulator))
    try:
        host = toolchain.target_host(args.target)
        emulator = toolchain.normalize_emulator(raw_emulator, host)
        compilers = toolchain.discover(REPO, args.target, args.sysroot, emulator)
    except ValueError as e:
        print(f'tools/test: {e}', file=sys.stderr)
        return EXIT_USAGE
    cross = host != toolchain.HOST
    # A cross target's results are its own: they neither read nor overwrite the host's state.
    args.state = args.state or str(REPO / 'build' / (f'test-state-{host}' if cross else 'test-state'))
    cut = compilers[args.cxx]
    branch = detect_branch(args)
    st = state.State(args.state, branch, args.cxx)
    revision = state.git(REPO, 'rev-parse', 'HEAD') or 'unknown'
    commit = revision[:12]
    dirty = state.git(REPO, 'status', '--porcelain')
    if dirty:
        commit += f' (+{len(dirty.splitlines())} uncommitted changes)'

    # Selection: every test, by path filter and tier, then each into the first stage claiming it.
    alltests = discover.discover(TESTS)
    for t in alltests:
        t.expected = st.secs(t.id)
    for f in filters:
        if f == '.':
            continue
        if not any(t.id == f or t.id.startswith(f) for t in alltests):
            print(f'tools/test: "{f}" is neither a stage ({" ".join(STAGES)}) nor a prefix of a test', file=sys.stderr)
            return EXIT_USAGE
    filters = [f for f in filters if f != '.']
    sel = [t for t in alltests if not filters or any(t.id == f or t.id.startswith(f) for f in filters)]
    if args.c23_gate:
        sel = [t for t in sel if t.standard == 'c23']
    if tier != 'nightly':
        sel = [t for t in sel if t.one('TIER') != 'nightly']
    changed = state.changed_files(REPO, args.base) if ('affected' in stages or 'affected-unit' in stages or tier in ('quick', 'fast')) else None
    skipped_xfail = 0
    if args.skip_xfail or tier == 'quick':
        before = len(sel)
        sel = [t for t in sel if not _is_known_xfail(t, cut, host)]
        skipped_xfail = before - len(sel)
    elif tier == 'fast' and not any(
            f in ('tests/features/ycxx.xfail', 'tests/features/ycxx.txt') or f.startswith('tests/draft/')
            for f in (changed or ())):
        # Known draft/ XFAILs dominate --fast wall time (10-45s each); PR/main CI still checks them for XPASS.
        before = len(sel)
        sel = [t for t in sel if not (t.suite == 'draft' and _is_known_xfail(t, cut, host))]
        skipped_xfail = before - len(sel)
    picked, plan, notes = set(), {}, {}
    loads = [0.0] * shard[1] if shard else None
    for s in stages:
        if s == 'failed':
            ts = [t for t in sel if t.id in st.failing]
            notes[s] = f'{len(st.failing)} failing in the last run of ' + ('main (new branch)' if st.inherited else branch)
        elif s == 'affected':
            ts, notes[s] = state.affected(changed, sel)
        elif s in TEST_STAGES:
            ts = [t for t in sel if t.stage == s]
        else:
            continue
        ts = [t for t in ts if t.id not in picked]
        picked |= {t.id for t in ts}  # before sharding: every shard must see the same stage lists
        if shard:
            ts, _ = state.shard(ts, st.secs, *shard, loads)
            notes[s] = (notes.get(s, '') + f'; shard {shard[0]}/{shard[1]}').lstrip('; ')
        ts.sort(key=lambda t: (-t.expected, t.id))  # longest first: the pool finishes together
        plan[s] = ts

    if args.list:
        for s, ts in plan.items():
            print(f'# {s}: {len(ts)} tests, ~{sum(t.expected for t in ts):.1f}s' + (f' ({notes[s]})' if s in notes else ''))
            for t in ts:
                print(f'{t.id}\t{t.expected:.2f}s')
        return EXIT_OK

    ui.title(f'ycxx tests: {" ".join(stages)}' + (f' (tier {tier})' if tier else ''))
    ui.info('repository', f'{REPO} @ {commit}, branch {branch}')
    ui.info('platform', f'{platform.system()} {platform.machine()}')
    if args.target:
        ui.info('target', f'{args.target} ({host})' + (f', sysroot {args.sysroot}' if args.sysroot else '') +
                (f', programs run by {shlex.join(emulator)}' if emulator else ''))
    meta = {'command': 'tools/test ' + shlex.join(sys.argv[1:] if argv is None else argv), 'started': started,
            'commit': commit, 'revision': revision, 'dirty': bool(dirty), 'branch': branch,
            'host': f'{platform.system()} {platform.release()} {platform.machine()}', 'target host': host,
            'compiler under test': args.cxx}
    if args.target:
        meta['target'] = f'{args.target} ({host})' + (f', run by {shlex.join(emulator)}' if emulator else '')
    standards = sorted({t.standard for ts in plan.values() for t in ts} or {'c++26'})
    if args.c23_compat:
        # This describes the requested runner mode. Actual query reuse needs
        # engine traces and cannot be inferred from a successful invocation.
        meta['c23 profile'] = args.c23_compat
        external = os.environ.get('YCXX_TEST_DAEMON') == '1'
        meta['c23 requested lifecycle'] = 'private' if use_private_daemon else 'external' if external else 'cold'
    contexts = {}
    work = REPO / 'build' / 'test-work' / (f'{args.cxx}-{host}' if cross else args.cxx)
    for standard in standards:
        selected = compilers if standard == 'c++26' else toolchain.discover(
            REPO, args.target, args.sysroot, emulator, standard=standard)
        selected_cut = selected[args.cxx]
        for compiler in selected.values():
            _report_compiler(ui, meta, compiler, selected_cut)
        if args.require_oracles and not all(selected[o].available for o in toolchain.ORACLES):
            print(f'tools/test: --require-oracles: an oracle is missing for {standard}', file=sys.stderr)
            return EXIT_USAGE
        if args.cxx != 'ycxx' and not selected_cut.available:
            print(f'tools/test: the compiler under test, {args.cxx}, is not found for {standard} '
                  f'({selected_cut.why_missing})', file=sys.stderr)
            return EXIT_USAGE
        if (args.cxx == 'ycxx' and selected_cut.features and not selected_cut.available
                and 'build' not in stages):
            print(f'tools/test: tests/features/ycxx.txt lists {standard} features but ycxx is not built '
                  f'({selected_cut.why_missing})', file=sys.stderr)
            return EXIT_USAGE
        contexts[standard] = kinds.Ctx(REPO, selected_cut, selected, args.oracle, work, args.timeout, host, emulator,
                                      c23_compat=args.c23_compat if standard == 'c23' else None)
    if shard:
        meta['shard'] = f'{shard[0]}/{shard[1]}'
    ui.info('state', f'{args.state}' + (' (no failures recorded for this branch: using main\'s)' if st.inherited else ''))
    if skipped_xfail:
        ui.info('xfail', f'skipped {skipped_xfail} known XFAIL test(s)')

    if not args.no_state:  # what this run alone learned, for --merge-state; none yet
        (Path(args.state) / 'last-run.json').unlink(missing_ok=True)
    logs = REPO / 'build' / 'test-logs'
    logs.mkdir(parents=True, exist_ok=True)
    records, results, shown, interrupted = [], {}, [0], [False]
    failed_stage = None
    private_daemon = _PrivateDaemon(REPO) if (use_private_daemon and args.cxx == 'ycxx') else None
    if private_daemon:
        ui.info('daemon', f'private ephemeral daemon ({private_daemon.runtime})')
    try:
        if args.c23_gate:
            from .c23_gate import probe
            if private_daemon:
                os.environ['YCXX_DAEMON'] = 'require'  # No local fallback for an individual fixture.
            witness = contexts['c23'].cut.exe
            meta['c23 start'] = probe(witness, args.c23_compat, bool(private_daemon))
        for s in stages:
            t0 = time.monotonic()
            if interrupted[0] or (failed_stage and stop_on_fail):
                why = 'interrupted' if interrupted[0] else f'stopped after the failing {failed_stage} stage'
                ui.section(s)
                ui.skip(s, f'(not run: {why})')
                records.append({'name': s, 'status': 'skip', 'secs': 0, 'detail': f'not run: {why}'})
                continue
            try:
                if s == 'policy':
                    ui.section('policy checks')
                    ok = policy_stage(ui, logs, records)
                elif s == 'build':
                    ui.section('build')
                    ok = build_stage(ui, logs, records, args.jobs)
                    # A warm build can replace ycxx while keeping the executable path.
                    for standard, ctx in contexts.items():
                        ycxx = ctx.compilers['ycxx']
                        fresh = toolchain.discover(REPO, args.target, args.sysroot, emulator, standard=standard)['ycxx']
                        identity = fresh.exe, fresh.version, fresh.why_missing
                        if identity != (ycxx.exe, ycxx.version, ycxx.why_missing):
                            ycxx.exe, ycxx.version, ycxx.why_missing = identity
                            _report_compiler(ui, meta, ycxx, ctx.cut)
                        if ok and ycxx is ctx.cut and ycxx.features and not ycxx.available:
                            ui.fail('ycxx not found after the build', ycxx.why_missing)
                            ok = False
                elif s == 'affected-unit':
                    labels = state.affected_ctest_labels(changed)
                    ui.section(f'affected-unit CTests ({", ".join(labels) or "none"})')
                    if labels:
                        pattern = '^(' + '|'.join(re.escape(l) for l in labels) + ')$'
                        ok = ctest_stage(ui, 'affected-unit', pattern, logs, records, args.jobs)
                    else:
                        ui.skip('affected-unit', '(no changed source areas map to CTest labels)')
                        records.append({'name': 'affected-unit', 'status': 'skip', 'secs': 0, 'detail': 'no affected CTest labels'})
                        ok = True
                elif s in ('unit', 'daemon'):
                    ui.section(f'{s} CTests')
                    ok = ctest_stage(ui, s, s, logs, records, args.jobs)
                else:
                    ts = plan[s]
                    ui.section(f'{s}: {len(ts)} tests' + (f' ({notes[s]})' if s in notes else ''))
                    ok = run_tests(ui, args, s, ts, contexts, results, shown, interrupted, max_failures=max_failures) if ts else True
                    bad = sum(1 for t in ts if t.id in results and results[t.id]['code'] not in accepted(args))
                    records.append({'name': s, 'status': 'interrupted' if interrupted[0] else 'ok' if ok else 'FAIL',
                                    'secs': time.monotonic() - t0,
                                    'detail': f'{len(ts)} tests, {bad} not passing' + (f'; {notes[s]}' if s in notes else '')})
            except KeyboardInterrupt:
                interrupted[0] = True
                ok = False
            if not ok and not interrupted[0]:
                failed_stage = failed_stage or s
        if args.c23_gate:
            meta['c23 end'] = probe(witness, args.c23_compat, bool(private_daemon))
    finally:
        if private_daemon:
            private_daemon.close(next(iter(contexts.values())).cut.exe)

    # The state: only what finished before any Ctrl-C (a test cut short proves nothing).
    if not args.no_state and results:
        kept = {k: (v['code'], v['secs']) for k, v in results.items()
                if not (interrupted[0] and v['code'] not in GOOD | {'UNSUPPORTED'})}
        st.update(kept, commit)

    # Summary and report.
    tests = list(results.values())
    for r in records:  # failed policy and build steps are failures in the report, with their logs
        if r['status'] == 'FAIL' and 'log' in r:
            tests.append({'name': f'[{r["name"]}]', 'code': 'FAIL', 'secs': r['secs'], 'steps': [r['detail']],
                          'error': 'see the log', 'output': r['log'], 'stage': 'policy/build', 'kind': 'command', 'link': ''})
    ui.title('Summary')
    counts = report.counts_of(tests)
    for r in records:
        if r['name'] in STAGES or r['status'] != 'ok':
            {'ok': ui.ok, 'skip': ui.skip, 'interrupted': ui.warn}.get(r['status'], ui.fail)(
                r['name'], f'({dur(r["secs"])}) {r["detail"]}')
    title = f'ycxx tests ({args.cxx})' + (f', tier {tier}' if tier else '') + (f', shard {args.shard}' if shard else '')
    meta['stages'] = ' '.join(stages)
    meta['time'] = dur(time.monotonic() - t_start)
    clean = {k: v for k, v in meta.items()}
    for r in records:
        r.pop('log', None)
    page = report.write(logs / 'report', title, clean, records, tests, REPO)
    ui.line()
    total_bad = sum(n for c, n in counts.items() if c not in accepted(args))
    if args.no_unsupported and not results and not interrupted[0]:
        failed_stage = failed_stage or 'selection'
        ui.fail('--no-unsupported', 'no test ran')
    summary = ', '.join(f'{c} {n}' for c, n in counts.items()) or 'no tests ran'
    if interrupted[0]:
        ui.warn(f'interrupted after {meta["time"]}', summary)
    elif failed_stage:
        ui.fail(f'failed in {meta["time"]}', f'{summary}; first failing stage: {failed_stage}')
    else:
        ui.ok(f'passed in {meta["time"]}', summary)
    unsup = counts.get('UNSUPPORTED', 0)
    if unsup:
        ui.info(f'{unsup} unsupported', ', '.join(f'{n} × {r}' for r, n in report.unsupported_reasons(tests).items()))
    ui.info('report', str(page or logs / 'report.md') + ' (and .md, .tsv, .json)')
    if interrupted[0]:
        return EXIT_INTERRUPTED
    return EXIT_FAIL if failed_stage or total_bad else EXIT_OK
