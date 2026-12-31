"""The compilers a run uses: the compiler under test and the oracles (DECISIONS §2.3, §5.4).

Clang 23 and GCC 16 come from $YCXX_CLANGXX and $YCXX_GXX, else from the toolchains.env that
libycxx's tools/toolchain/provision writes, else clang++-23 and g++-16 on PATH. ycxx comes
from $YCXX, else bin/ycxx or ycxx in $YCXX_BUILD_DIR (default build/; relative to the repository).

Each compiler has features, the kinds of work it can do: `syntax` (accept/reject), `preprocess`
(-E), `run` (build and run a program; for ycxx, the interpreter first) and `incremental` (the
daemon's incremental mode, DECISIONS §4.2). The oracles have all of them (their incremental mode
is emulated by a cold run on the edited files). ycxx has what tests/features/ycxx.txt lists, so
that a test needing what ycxx cannot do yet is UNSUPPORTED with that reason; when ycxx learns
to do it, the line is added and the tests start counting.

A run can target another machine than the host (`tools/test --target`, #1991): ycxx and Clang
get `--target=` and `--sysroot=`, the features and expected failures are the target's (its host
name, as `linux-arm64` for aarch64-unknown-linux-gnu), and run tests' programs run through an
emulator. GCC has no `--target`, so a cross run has no GCC oracle.
"""
import os, platform, re, shutil, subprocess, sys
from dataclasses import dataclass, field
from pathlib import Path

C23_STAGES = ('syntax', 'preprocess', 'run')
C23_FEATURES = tuple(f'c23-{stage}' for stage in C23_STAGES)
FEATURES = ('syntax', 'preprocess', 'run', 'incremental', 'openmp-experimental', *C23_FEATURES)
ORACLES = ('clang', 'gcc')

# file:line:col: error: ... (GCC and Clang, and the form ycxx's c++-compatible front emits,
# DECISIONS §4.7). Notes and warnings are not errors; WARNING finds the warnings.
DIAG = re.compile(r'^(?P<file>[^:\n]+):(?P<line>\d+):(?P<col>\d+): (?:fatal )?error: ', re.M)
WARNING = re.compile(r'^(?P<file>[^:\n]+):(?P<line>\d+):(?P<col>\d+): warning: ', re.M)
PRIMARY_ERROR = re.compile(rf'(?:{DIAG.pattern}|^ycxx: (?:fatal )?error: )(?P<message>[^\r\n]+)', re.M)
UNLOCATED_ERROR = re.compile(r'^(?:[^\s:][^:\r\n]*: )?(?:fatal )?error: (?P<message>[^\r\n]+)', re.M)
LINK_PROCESS_ERROR = re.compile(
    r'^(?:(?:invalid|unknown|unrecognized|unsupported) (?:command[- ]line )?(?:argument|option)\b'
    r'|(?:cannot|could not|failed to|unable to) '
    r'(?:execute|launch|run|spawn|start|find (?:(?:a |the )?linker|[\'\"]?ld))\b'
    r'|(?:invalid linker name|missing argument|argument to)\b)'
)
NATIVE_FRONTEND_GUARDS = (
    'C23 preprocessing is unavailable',
    'expected a supported C ',
    'invalid or unsupported C ',
    'unsupported C ',
)
XFAIL_DIAGNOSTIC = '\tfirst-error: '


@dataclass
class Compiler:
    name: str
    exe: str | None
    features: set = field(default_factory=set)
    xfail: dict = field(default_factory=dict)  # test id -> reason (ycxx: tests/features/ycxx.xfail)
    version: str = ''
    why_missing: str = ''
    target_flags: list = field(default_factory=list)  # --target= and --sysroot= of a cross run
    why_lacking: dict = field(default_factory=dict)  # feature -> why this run cannot use it

    standard: str = 'c++26'

    @property
    def available(self):
        return self.exe is not None

    def _diag_flags(self):
        # The oracles in their strictest conformance mode (GCC only warns about some ill-formed
        # code, such as narrowing, without -pedantic-errors), with plain diagnostics.
        return {'gcc': ['-pedantic-errors', '-fdiagnostics-plain-output'],
                'clang': ['-pedantic-errors', '-fno-color-diagnostics']}.get(self.name, [])

    def _fixture_flags(self, flags):
        # Only YCXX selects a compatibility profile. Filter after fixture
        # validation for each actual compiler, including a second -E oracle.
        if self.standard == 'c23' and self.name != 'ycxx':
            return [f for f in flags if f not in ('-fcompat=spec', '-fcompat=gcc', '-fcompat=clang')]
        return flags

    def syntax(self, src, flags=()):
        return [self.exe, f'-std={self.standard}', *self.target_flags, '-fsyntax-only', *self._diag_flags(),
                *self._fixture_flags(flags), src]

    def preprocess(self, src, flags=()):
        return [self.exe, f'-std={self.standard}', *self.target_flags, '-E', *self._fixture_flags(flags), src]

    def build(self, src, out, flags=()):
        # ycxx: the same c++-compatible command line; its interpreter will sit behind it (§4.6).
        return [self.exe, f'-std={self.standard}', *self.target_flags, *self._diag_flags(),
                *self._fixture_flags(flags), src, '-o', out]

    def lacks(self, feature):
        """Why this compiler cannot do `feature`, or '' when it can."""
        if self.standard == 'c23' and feature in C23_FEATURES:
            feature = feature.removeprefix('c23-')
        if feature in self.why_lacking:
            return self.why_lacking[feature]
        if feature not in self.features:
            if self.name == 'ycxx':
                return f'ycxx cannot do "{feature}" yet (tests/features/ycxx.txt)'
            return f'{self.name} has no "{feature}"'
        if not self.available:
            return f'{self.name} not found ({self.why_missing})'
        return ''


def errors_in(text, cwd, pattern=DIAG):
    """The error locations (with pattern=WARNING, the warnings') in a compiler's output:
    [(absolute path, line, col)]."""
    out = []
    for m in pattern.finditer(text):
        p = Path(m['file'])
        p = p if p.is_absolute() else Path(cwd) / p
        out.append((os.path.realpath(p), int(m['line']), int(m['col'])))
    return out


def first_error(text):
    match = PRIMARY_ERROR.search(text)
    return match['message'].strip() if match else None


def has_unlocated_process_error(text, compiler_name, *, link_stage=False):
    """Recognize driver failures. At link time require an option or launch error."""
    for match in UNLOCATED_ERROR.finditer(text):
        message = match['message']
        if compiler_name == 'ycxx' and message.startswith(NATIVE_FRONTEND_GUARDS):
            continue
        if compiler_name == 'clang' and message.startswith('too many errors emitted, stopping now'):
            continue
        if not link_stage or LINK_PROCESS_ERROR.match(message):
            return True
    return False


def has_native_frontend_guard(text, compiler_name):
    if compiler_name != 'ycxx':
        return False
    return any(match['message'].startswith(NATIVE_FRONTEND_GUARDS)
               for pattern in (PRIMARY_ERROR, UNLOCATED_ERROR) for match in pattern.finditer(text))


def load_toolchains_env():
    """libycxx's toolchains.env, for the variables not already set (as its env.sh does)."""
    base = os.environ.get('YCXX_TOOLCHAINS') or os.path.join(
        os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share'), 'ycxx', 'toolchains')
    conf = Path(base) / 'toolchains.env'
    if not conf.is_file():
        return None
    for line in conf.read_text().splitlines():
        k, sep, v = line.partition('=')
        if sep and re.fullmatch(r'YCXX_[A-Z_]+', k) and not os.environ.get(k):
            os.environ[k] = v
    if sys.platform == 'darwin' and not os.environ.get('SDKROOT') and os.environ.get('YCXX_SDKROOT'):
        os.environ['SDKROOT'] = os.environ['YCXX_SDKROOT']
    return conf


def _version(exe):
    try:
        p = subprocess.run([exe, '--version'], capture_output=True, text=True, timeout=20)
        return (p.stdout or p.stderr).splitlines()[0].strip() if (p.stdout or p.stderr) else ''
    except (OSError, subprocess.TimeoutExpired):
        return ''


def _find(var, names):
    if os.environ.get(var):
        exe = os.environ[var]
        return (shutil.which(exe) or (exe if os.access(exe, os.X_OK) else None)), f'${var}={exe} is not executable'
    for n in names:
        if shutil.which(n):
            return shutil.which(n), ''
    return None, f'set ${var}, or provision with deps/libycxx/tools/toolchain/provision'


# The host, as tests/features/ycxx.txt names it: `darwin-arm64`, `linux-x86_64`, `linux-arm64`.
HOST = '{}-{}'.format({'darwin': 'darwin', 'linux': 'linux'}.get(sys.platform, sys.platform),
                      platform.machine().lower().replace('aarch64', 'arm64'))
# The targets a run can name with `--target`, by the host name of the machine they run on.
TARGETS = {
    'aarch64-unknown-linux-gnu': 'linux-arm64', 'aarch64-linux-gnu': 'linux-arm64',
    'x86_64-pc-linux-gnu': 'linux-x86_64', 'x86_64-unknown-linux-gnu': 'linux-x86_64',
    'x86_64-linux-gnu': 'linux-x86_64', 'arm64-apple-darwin': 'darwin-arm64',
    'aarch64-apple-darwin': 'darwin-arm64',
    'wasm32-unknown-unknown': 'wasm32-unknown', 'wasm32': 'wasm32-unknown',
    'wasm32-wasip1': 'wasm32-wasip1', 'wasm32-wasi': 'wasm32-wasip1',
    'wasm32-unknown-wasip1': 'wasm32-wasip1', 'wasm32-unknown-wasi': 'wasm32-wasip1',
    'wasm64-unknown-unknown': 'wasm64-unknown', 'wasm64': 'wasm64-unknown',
    'wasm64-wasip1': 'wasm64-wasip1', 'wasm64-wasi': 'wasm64-wasip1',
    'wasm64-unknown-wasip1': 'wasm64-wasip1', 'wasm64-unknown-wasi': 'wasm64-wasip1',
}


def target_host(target):
    """The host name (`linux-arm64`) of a --target triple; the host's own without one."""
    if not target:
        return HOST
    if target not in TARGETS:
        raise ValueError(f'unknown --target {target} (known: {", ".join(TARGETS)})')
    return TARGETS[target]


def is_freestanding_wasm_host(host):
    return host in ('wasm32-unknown', 'wasm64-unknown')


def normalize_emulator(emulator, host):
    """Normalize an emulator argv tuple for the target host.

    For `wasmtime` targeting WASI, ensure `--dir=.`, `-W memory64=y` on wasm64, and `--`
    before the module path unless the caller already supplied those options. Non-wasmtime
    emulators are returned unchanged.
    """
    if not emulator:
        return ()
    cmd = list(emulator)
    if Path(cmd[0]).name != 'wasmtime':
        return tuple(cmd)
    sep = cmd.index('--') if '--' in cmd else len(cmd)
    opts = cmd[:sep]
    insert = []
    if host == 'wasm64-wasip1' and not any('memory64' in a for a in opts):
        insert.extend(['-W', 'memory64=y'])
    if not any(a == '--dir' or a.startswith('--dir=') for a in opts) and '--invoke' not in opts:
        insert.append('--dir=.')
    if insert:
        cmd[sep:sep] = insert
        sep += len(insert)
    if '--' not in cmd:
        cmd.append('--')
    return tuple(cmd)


def ycxx_features(repo, host=HOST):
    """tests/features/ycxx.txt (or $YCXX_FEATURES, for the driver's self-test): one feature per
    line, optionally followed by the hosts it is limited to (`run darwin-arm64`: ycxx builds
    executables only for the target it has)."""
    path = Path(os.environ['YCXX_FEATURES']) if os.environ.get('YCXX_FEATURES') else repo / 'tests' / 'features' / 'ycxx.txt'
    feats = set()
    for line in path.read_text().splitlines() if path.is_file() else ():
        words = line.split('#', 1)[0].split()
        if words:
            if words[0] not in FEATURES:
                raise ValueError(f'{path}: unknown feature "{words[0]}" (known: {", ".join(FEATURES)})')
            if len(words) == 1 or host in words[1:]:
                feats.add(words[0])
    return feats


def ycxx_xfails(repo, host=HOST):
    """Read `<test id>[@<host>] <reason>` from tests/features/ycxx.xfail. A host qualifier
    limits the expected failure to that host using the same names as ycxx.txt. An optional
    tab followed by `first-error: ` records the expected primary diagnostic."""
    path = repo / 'tests' / 'features' / 'ycxx.xfail'
    out = {}
    for number, line in enumerate(path.read_text().splitlines() if path.is_file() else (), 1):
        line, marker, diagnostic = line.partition(XFAIL_DIAGNOSTIC)
        # A comment starts with a `#` that begins the line or follows white space and is not an
        # issue number: a reason keeps its `#123` or `(#123)`.
        line = re.split(r'(?:^|\s)#(?!\d)', line, maxsplit=1)[0].strip()
        if line:
            entry, _, why = line.partition(' ')
            test, qualified, entry_host = entry.partition('@')
            if marker and not diagnostic.strip():
                raise ValueError(f'{path}:{number}: first-error needs a diagnostic')
            if not qualified or entry_host == host:
                out[test] = why.strip() or '(no reason given)'
                if marker:
                    out[test] += marker + diagnostic.strip()
    return out


def discover(repo, target=None, sysroot=None, emulator=(), *, standard='c++26'):
    """{name: Compiler} for ycxx, clang and gcc, compiling for `target` (a triple; the host's
    when None) with `sysroot`. A cross target's programs run only through `emulator`."""
    load_toolchains_env()
    host = target_host(target)
    cross = host != HOST
    target_flags = ([f'--target={target}'] if target else []) + ([f'--sysroot={sysroot}'] if sysroot else [])
    out = {}
    exe, why = _find('YCXX', ())
    if not exe:
        # Relative to the repository, as tools/build; absolute, since tests run in their own directories.
        build = repo / (os.environ.get('YCXX_BUILD_DIR') or 'build')
        for cand in (build / 'bin' / 'ycxx', build / 'ycxx'):
            if os.access(cand, os.X_OK):
                exe = os.path.abspath(cand)
                break
        else:
            why = f'set $YCXX or build it ({build / "bin" / "ycxx"})'
    features = ycxx_features(repo, host)
    if standard == 'c23':
        features = {stage for stage in C23_STAGES if f'c23-{stage}' in features}
    out['ycxx'] = Compiler('ycxx', exe, features, ycxx_xfails(repo, host), why_missing=why,
                           target_flags=target_flags, standard=standard)
    if standard == 'c23':
        out['ycxx'].why_lacking = {
            stage: f'ycxx cannot do "c23-{stage}" yet (tests/features/ycxx.txt)'
            for stage in C23_STAGES if stage not in features
        }
    if cross:
        out['ycxx'].why_lacking['openmp-experimental'] = 'experimental OpenMP requires a native x86-64 Linux build'
    drivers = (('clang', 'YCXX_CLANG', ('clang-23',)), ('gcc', 'YCXX_GCC', ('gcc-16',))) if standard == 'c23' else (
        ('clang', 'YCXX_CLANGXX', ('clang++-23',)), ('gcc', 'YCXX_GXX', ('g++-16',)))
    oracle_features = C23_STAGES if standard == 'c23' else ('syntax', 'preprocess', 'run', 'incremental')
    for name, var, names in drivers:
        exe, why = _find(var, names)
        if name == 'gcc' and cross:
            exe, why = None, f'GCC has no --target, so a run for {target} has no GCC oracle'
        out[name] = Compiler(name, exe, set(oracle_features), why_missing=why,
                             target_flags=target_flags if name == 'clang' else [], standard=standard)
    if is_freestanding_wasm_host(host):
        for c in out.values():
            c.why_lacking['run'] = f'{target} is a freestanding target without a hosted runtime'
    elif cross and not emulator:
        for c in out.values():
            c.why_lacking['run'] = f'{target} programs do not run on {HOST} without an emulator (--emulator)'
    for c in out.values():
        if c.available:
            c.version = _version(c.exe) or '(no --version)'
    return out
