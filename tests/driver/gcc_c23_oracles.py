"""Observe literal-option GCC C23 verdicts and classify their capability evidence."""

from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import PurePosixPath
import re
import tempfile

from .toolchain import DIAG, has_native_frontend_guard, has_unlocated_process_error
from .transcript import C_SUITE_STREAM_LIMIT, Transcript


CASE_DIRECTORY = PurePosixPath('gcc/testsuite/gcc.dg')
ALLOWED_OPTIONS = {b'-std=c23', b'-pedantic', b'-pedantic-errors', b'-Werror'}
ALLOWED_PREPROCESS_OPTIONS = ALLOWED_OPTIONS | {b'-ffreestanding', b'-Wsystem-headers'}
SIMPLE_DIRECTIVES = {b'dg-do', b'dg-options', b'dg-error', b'dg-warning', b'dg-message'}
SOURCE_PART = re.compile(
    rb'(?P<comment>/\*.*?\*/|//[^\r\n]*)'
    rb'|"(?:\\.|[^"\\\r\n])*"'
    rb"|'(?:\\.|[^'\\\r\n])*'",
    re.DOTALL,
)
DIRECTIVE = re.compile(rb'\{\s*(dg-[a-z-]+)\b')
TARGET_SELECTOR = re.compile(rb'\{\s*(?:target|xfail)\b')
ACTION = re.compile(rb'\{\s*dg-do\s+(compile|preprocess)\s*\}')
LITERAL_OPTIONS = re.compile(rb'\{\s*dg-options\s+"([^"\r\n]*)"\s*\}')


@dataclass(frozen=True)
class Case:
    path: PurePosixPath
    sha256: str
    directives: tuple[str, ...]
    options: tuple[str, ...] = ()
    expected_syntax: str = ''
    deferred: str = ''
    phase: str = ''
    expected_preprocess: str = ''


def classify(path, sha256, source):
    comments = b'\n'.join(match['comment'] for match in SOURCE_PART.finditer(source) if match['comment'])
    directives = Counter(DIRECTIVE.findall(comments))
    names = tuple(name.decode('ascii') for name in sorted(directives))
    action = ACTION.search(comments)
    if directives[b'dg-do'] != 1 or not action:
        return Case(path, sha256, names, deferred='other-operation-or-target')
    phase = 'preprocess' if action[1] == b'preprocess' else 'syntax'
    if directives.keys() - SIMPLE_DIRECTIVES or TARGET_SELECTOR.search(comments):
        return Case(path, sha256, names, deferred='other-harness-directives-or-target', phase=phase)
    options = LITERAL_OPTIONS.findall(comments)
    if directives[b'dg-options'] != 1 or len(options) != 1:
        return Case(path, sha256, names, deferred='nonliteral-options', phase=phase)
    flags = options[0].split()
    allowed = ALLOWED_PREPROCESS_OPTIONS if phase == 'preprocess' else ALLOWED_OPTIONS
    if flags.count(b'-std=c23') != 1 or set(flags) - allowed:
        return Case(path, sha256, names, deferred='other-compiler-flags', phase=phase)
    # DECISIONS §2.4. Only the presence of an expected error informs
    # the raw verdict. Never use a borrowed diagnostic pattern.
    expected = 'rejected' if directives[b'dg-error'] else 'accepted'
    return Case(path, sha256, names, tuple(option.decode('ascii') for option in flags), phase=phase,
                expected_syntax=expected if phase == 'syntax' else '',
                expected_preprocess=expected if phase == 'preprocess' else '')


def cases(root, verified_files):
    for path in map(PurePosixPath, sorted(verified_files)):
        if path.parent == CASE_DIRECTORY and path.name.startswith('c23') and path.suffix == '.c':
            yield classify(path, verified_files[str(path)], (root / path).read_bytes())


def action_verdict(result, phase='syntax'):
    if result.status is None:
        return 'timeout'
    if result.status == 0:
        return 'accepted'
    diagnostics = result.stderr
    if phase == 'syntax':
        diagnostics += '\n' + result.stdout
    if result.status != 1 or 'internal compiler error:' in diagnostics or not DIAG.search(diagnostics):
        return 'process-error'
    return 'rejected'


def capability_evidence(case, compiler, expected, verdict, result):
    if verdict == 'accepted':
        return 'verified-acceptance' if expected == 'accepted' else 'unexpected-acceptance'
    if result.status != 1:
        return verdict
    # Preprocessing stdout is source output. In syntax either stream can report a
    # process failure or frontend guard.
    diagnostics = result.stderr
    if case.phase == 'syntax':
        diagnostics += '\n' + result.stdout
    if 'internal compiler error:' in diagnostics:
        return 'process-error'
    if has_unlocated_process_error(diagnostics, compiler.name):
        return 'process-error'
    if has_native_frontend_guard(diagnostics, compiler.name):
        return 'frontend-guard'
    if verdict == 'process-error':
        return verdict
    return 'unverified-rejection'


def observe(case, root, compiler, timeout, compatibility):
    if case.deferred:
        return {'verdict': 'deferred', 'reason': case.deferred, 'evidence': 'deferred'}
    if not compiler.available:
        return {'verdict': 'compiler-unavailable', 'reason': compiler.why_missing, 'evidence': 'compiler-unavailable'}
    reason = ('compiler is configured for a different standard' if compiler.standard != 'c23'
              else compiler.lacks(f'c23-{case.phase}'))
    if reason:
        return {'verdict': 'unsupported', 'reason': reason, 'evidence': 'unsupported'}

    extras = {'gcc': ('-fdiagnostics-plain-output',), 'clang': ('-fno-caret-diagnostics',),
              'ycxx': (f'-fcompat={compatibility}',)}.get(compiler.name, ())
    stop = '-E' if case.phase == 'preprocess' else '-fsyntax-only'
    source = root / case.path
    command = [compiler.exe, *compiler.target_flags, *case.options, stop, *extras, source]
    transcript = Transcript(split_limit=C_SUITE_STREAM_LIMIT)
    with tempfile.TemporaryDirectory(prefix=f'ycxx-gcc-c23-{case.phase}-') as work:
        result = transcript.run(case.phase, command, cwd=work, timeout=timeout)
    verdict = result.capture_error or action_verdict(result, case.phase)
    expected = case.expected_preprocess if case.phase == 'preprocess' else case.expected_syntax
    return {'verdict': verdict, 'exit_status': result.status, 'transcript': transcript.output(),
            'evidence': result.capture_error or capability_evidence(case, compiler, expected, verdict, result),
            f'matches_upstream_{case.phase}': verdict == expected if verdict in ('accepted', 'rejected') else None}


def run(root, revision, verified_files, compilers, *, jobs=1, timeout=60, compatibility='spec'):
    """Return syntax and preprocess observations and deferrals from the verified external cache."""
    root = root.resolve()
    selected = list(cases(root, verified_files))

    def report(case):
        return {
            'path': str(case.path), 'sha256': case.sha256, 'directives': case.directives,
            'options': case.options, 'phase': case.phase, 'expected_syntax': case.expected_syntax,
            'expected_preprocess': case.expected_preprocess, 'deferred': case.deferred,
            'compilers': {name: observe(case, root, compiler, timeout, compatibility)
                          for name, compiler in compilers.items()},
        }

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        rows = list(pool.map(report, selected))
    totals = {name: dict(Counter(row['compilers'][name]['verdict'] for row in rows)) for name in compilers}
    evidence_totals = {name: dict(Counter(row['compilers'][name]['evidence'] for row in rows)) for name in compilers}
    phases = ('syntax', 'preprocess')
    matched = {f'matched_upstream_{phase}': {
        name: sum(row['compilers'][name].get(f'matches_upstream_{phase}') is True for row in rows)
        for name in compilers} for phase in phases}
    return {'suite': 'gcc-c23', 'upstream_revision': revision, 'standard': 'c23', 'phases': phases,
            'ycxx_compatibility': compatibility, 'case_count': len(rows), 'cases': rows, 'totals': totals,
            'evidence_totals': evidence_totals, **matched, 'compilers': {name: c.version for name, c in compilers.items()}}
