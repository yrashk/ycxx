"""Finding tests, their kinds, identities and directives (docs/TESTING.md, "Writing tests").

A test's identity is its path under tests/ (`own/smoke/ok.accept.cpp`). It is what the state
(durations, last failures), sharding, selection and reports key on, so it is stable as long as
the file is not moved.
"""
import re
from dataclasses import dataclass, field
from pathlib import Path

from . import pp_tokens

KINDS = {  # file suffix -> kind
    '.accept.cpp': 'accept', '.reject.cpp': 'reject', '.pp.cpp': 'preprocess',
    '.run.cpp': 'run', '.diff.cpp': 'diff', '.incr': 'incremental',
    '.accept.c': 'accept', '.reject.c': 'reject', '.pp.c': 'preprocess', '.run.c': 'run',
}
# The suites (top-level directories of tests/) and the stage of the fail-fast pyramid each
# belongs to (DECISIONS §9.2): the core oracles, then the wider suites. Others: "rest".
SUITE_STAGE = {'draft': 'core', 'own': 'core', 'wg14': 'core', 'diff': 'wider', 'incremental': 'wider'}
NOT_SUITES = {'driver', 'features', 'bootstrap'}  # bootstrap: #4's toolchain smoke test, run by tools/build
C23_ROOTS = (Path('own', 'c23'), Path('wg14', 'c23'))

DIRECTIVE = re.compile(r'^\s*//\s*(REQUIRES|XFAIL|FLAGS|TIMEOUT|EXIT|STDOUT|CHECKS|STDOUT-CHECKS|PP-COMPARE|'
                       r'PP-EXPECT(?:\[(?:clang|gcc)\])?|PP-MODULES|CHECK-XFAIL|EXIT-CHECK|'
                       r'DRAFT-PART|DRAFT-UNIT|DRAFT-DIAGNOSTICS|DRAFT-PP-IMPORTS|ORACLE|DIFF|ACTION|MAIN|TIER|PEER|PEER-WITH|PARITY):(.*)$')
PP_EXPECT = re.compile(r'^\s*//\s*PP-EXPECT(?:\[(?:clang|gcc)\])?:')
# An expected error: `//! error` on its line, `//! error@+1` / `@-2` relative, `@12` absolute,
# and an optional column, `//! error@+1:5`. `//! error[gcc]` applies only to GCC.
# `//! warning` expects a warning the same way.
MARKER = re.compile(r'//!\s*(?P<severity>error|warning)(?:(?<=error)\[(?P<compiler>[a-z]+)\])?'
                    r'(?:@(?P<line>[+-]?\d+))?(?::(?P<column>\d+))?')


@dataclass
class Test:
    id: str
    path: Path
    suite: str
    kind: str
    directives: dict = field(default_factory=dict)  # key -> [values]

    @property
    def standard(self):
        return 'c23' if self.path.suffix == '.c' else 'c++26'

    @property
    def stage(self):
        return SUITE_STAGE.get(self.suite, 'rest')

    def one(self, key, default=None):
        v = self.directives.get(key)
        return v[-1] if v else default

    def check_groups(self, host=None):
        modes = [key for key in ('CHECKS', 'STDOUT-CHECKS') if key in self.directives]
        if not modes:
            if 'EXIT-CHECK' in self.directives:
                raise ValueError('EXIT-CHECK needs CHECKS')
            return ()
        if len(modes) != 1:
            raise ValueError('use CHECKS or STDOUT-CHECKS')
        if self.kind != 'run' or self.suite != 'own' or 'DRAFT-UNIT' in self.directives:
            raise ValueError('named checks require a standalone own/ runtime test')
        groups, names = [], set()
        for spec in ' '.join(self.directives[modes[0]]).split():
            spec, host_separator, only = spec.partition('@')
            if host_separator and (modes[0] != 'CHECKS'
                                   or not re.fullmatch(r'(?:(?:linux|darwin)-)?(?:x86_64|arm64)', only)):
                raise ValueError('only CHECKS accepts a host or architecture after @')
            check, separator, count = spec.partition('*')
            if separator and (modes[0] != 'STDOUT-CHECKS' or not count.isdecimal() or int(count) < 1):
                raise ValueError('only STDOUT-CHECKS accepts a positive line count after *')
            if check in names or not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*', check):
                raise ValueError('CHECKS requires unique lower-case names separated by spaces')
            names.add(check)
            if host is None or not only or host == only or host.partition('-')[2] == only:
                groups.append((check, int(count) if separator else 1))
        if not names:
            raise ValueError('CHECKS requires unique lower-case names separated by spaces')
        if 'EXIT-CHECK' in self.directives:
            exits = self.directives['EXIT-CHECK']
            if (modes[0] != 'CHECKS' or len(exits) != 1 or exits[0] not in names
                    or (exits[0], 1) not in groups):
                raise ValueError('EXIT-CHECK must name one applicable CHECKS result')
        return tuple(groups)

    def named_checks(self, host=None):
        return tuple(name for name, _ in self.check_groups(host))


def kind_of(path):
    for suffix, kind in KINDS.items():
        if path.name.endswith(suffix):
            return kind
    return None


def c23_peers(path, kind, directives):
    """Check every peer before invoking any compiler. C23 flags cannot add other inputs."""
    if 'PEER' not in directives and 'PEER-WITH' not in directives:
        return []
    if kind != 'run' or not directives.get('PEER'):
        raise ValueError('C23 PEER needs a .run.c test and a companion')
    if directives.get('PEER-WITH', ['clang']) not in (['clang'], ['apple-clang']):
        raise ValueError('C23 PEER-WITH requires one peer compiler')
    names = [v.strip() for v in directives['PEER']]
    for name in names:
        if not re.fullmatch(r'[a-zA-Z0-9_][a-zA-Z0-9_.-]*\.(?:c|C|cpp)', name):
            raise ValueError(f'invalid C23 PEER filename: {name}')
        peer = path.parent / name
        if peer.is_symlink() or not peer.is_file() or peer.samefile(path):
            raise ValueError(f'C23 PEER must name a separate regular sibling source: {name}')
    return names


def directives_of(text, incremental=False):
    out = {}
    for line in text.splitlines():
        if incremental and (line.startswith('--- ') or line.startswith('=== ')):
            break  # an incremental test's directives are in its header
        m = DIRECTIVE.match(line)
        if m:
            out.setdefault(m[1], []).append(m[2].strip())
    return out


def markers_in(text, severity='error', *, compiler=None, pp_literals=False, standard='c++26'):
    """[(line, col or None)] of the diagnostic locations expected for the compiler under test."""
    out = []
    if pp_literals:
        text = pp_tokens.without_literals(text, standard=standard)
    for n, line in enumerate(text.splitlines(), 1):
        if pp_literals and PP_EXPECT.match(line):
            continue
        for m in MARKER.finditer(line):
            if m['severity'] != severity or m['compiler'] not in (None, compiler):
                continue
            at = m['line']
            target = n if at is None else (n + int(at) if at[0] in '+-' else int(at))
            col = m['column']
            out.append((target, int(col) if col else None))
    return out


def discover(tests_dir):
    out = []
    resolved_tests_dir = tests_dir.resolve()
    for p in sorted(tests_dir.rglob('*')):
        rel = p.relative_to(tests_dir)
        if not p.is_file() or rel.parts[0] in NOT_SUITES or len(rel.parts) < 2:
            continue
        kind = kind_of(p)
        if not kind:
            continue
        if rel.parts[0] == 'wg14' and p.suffix != '.c':
            continue
        if p.suffix == '.c':
            # Keep C fixtures within their protected roots, including in scratch trees.
            c23_root = next((root for root in C23_ROOTS if rel.is_relative_to(root)), None)
            if (c23_root is None or p.is_symlink() or
                    not p.resolve().is_relative_to(resolved_tests_dir / c23_root)):
                continue
        text = p.read_text(encoding='utf-8', errors='replace')
        out.append(Test(rel.as_posix(), p, rel.parts[0], kind, directives_of(text, kind == 'incremental')))
    return out
