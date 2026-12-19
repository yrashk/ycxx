"""Run unchanged c-testsuite single-exec cases from a verified external inventory."""

from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
import tempfile

from .toolchain import has_unlocated_process_error
from .transcript import C_SUITE_STREAM_LIMIT, Transcript


BASELINE_REVISION = '5c7275656d751de0e68b2d340a95b5681858ed07'
CASE_DIRECTORY = PurePosixPath('tests/single-exec')
# Observed with -std=c23 -pedantic-errors on x86-64 Linux with GCC 16.2 and Clang 23.1.6.
STRICT_REJECTIONS = {
    '00095.c': 'conversion between a function pointer and void *',
    '00144.c': 'discarded pointer target qualifiers',
    '00170.c': 'forward enum declaration without a fixed underlying type',
    '00209.c': 'forward enum declaration without a fixed underlying type',
    '00210.c': 'conversion between a function pointer and void *',
    '00213.c': 'GNU statement expression',
    '00214.c': 'GNU statement expression',
    '00216.c': 'GNU empty struct',
}
# The upstream runner does not add -lm. Clang emitted a sin call for this case.
MATH_LINK = '00174.c'


@dataclass(frozen=True)
class Case:
    path: PurePosixPath
    sha256: str
    expected_sha256: str | None
    tags: tuple[str, ...]
    origin: dict[str, str]
    link_flags: tuple[str, ...]
    strict_reference_rejection: str
    deferred: str


def cases(root, revision, verified_files):
    known_revision = revision == BASELINE_REVISION
    for path in map(PurePosixPath, sorted(verified_files)):
        if path.parent != CASE_DIRECTORY or path.suffix != '.c':
            continue
        tags_path = path.with_suffix('.c.tags')
        tags = tuple((root / tags_path).read_text(encoding='utf-8').split()) if str(tags_path) in verified_files else ()
        origin_path = next((candidate for candidate in (path.with_suffix('.c.otags'), path.with_suffix('.c.otag'))
                            if str(candidate) in verified_files), None)
        origin = {}
        if origin_path is not None:
            for line in (root / origin_path).read_text(encoding='utf-8').splitlines():
                key, separator, value = line.partition('=')
                if separator:
                    origin[key] = value
        expected_sha256 = verified_files.get(str(path.with_suffix('.c.expected')))
        missing_origin = not all(origin.get(key) for key in ('org', 'repository', 'version', 'path'))
        deferred = 'missing case origin metadata' if missing_origin else ''
        if expected_sha256 is None:
            deferred = 'missing upstream expected output'
        yield Case(path, verified_files[str(path)], expected_sha256, tags, origin,
                   ('-lm',) if known_revision and path.name == MATH_LINK else (),
                   STRICT_REJECTIONS.get(path.name, '') if known_revision else '', deferred)


def status_for(result, phase):
    if result.status is None:
        return 'timeout'
    if result.status < 0 or (phase != 'run' and result.status not in (0, 1)) or result.status == 127:
        return 'process-error'
    return f'{phase}-fail' if result.status else 'pass'


def run_one(case, root, compiler, timeout, compatibility, emulator):
    if case.deferred:
        return {'verdict': 'deferred', 'evidence': 'deferred', 'reason': case.deferred}
    if not compiler.available:
        return {'verdict': 'compiler-unavailable', 'evidence': 'compiler-unavailable', 'reason': compiler.why_missing}
    reason = ('compiler is configured for a different standard' if compiler.standard != 'c23'
              else compiler.lacks('c23-run'))
    if reason:
        return {'verdict': 'unsupported', 'evidence': 'unsupported', 'reason': reason}

    transcript = Transcript(split_limit=C_SUITE_STREAM_LIMIT)
    flags = {'ycxx': (f'-fcompat={compatibility}',), 'clang': ('-fno-caret-diagnostics',)}.get(compiler.name, ())
    statuses = {}
    with tempfile.TemporaryDirectory(prefix='ycxx-c-testsuite-') as directory:
        work = Path(directory)
        object_file, program = work / 'case.o', work / 'case'
        commands = [
            ('compile', compiler.build(root / case.path, object_file, (*flags, '-c'))),
            ('link', [*compiler.build(object_file, program, flags), *case.link_flags]),
            ('run', [*emulator, program]),
        ]
        for phase, command in commands:
            if phase == 'run':
                expected = (root / case.path.with_suffix('.c.expected')).read_bytes()
                result = transcript.run(phase, command, cwd=work, timeout=timeout, env={'LC_ALL': 'C'},
                                        combined_limit=len(expected))
                actual = result.combined
                transcript.check(f'compare combined stdout and stderr with {case.path}.expected')
                transcript.note(f'combined output: {actual!r}')
                if len(actual) > len(expected):
                    transcript.note('output exceeded expected length, showing first excess byte only')
            else:
                result = transcript.run(phase, command, cwd=work, timeout=timeout)
            statuses[phase] = result.status
            verdict = status_for(result, phase)
            if phase != 'run' and result.capture_error:
                return {'verdict': result.capture_error, 'evidence': result.capture_error,
                        'exit_status': statuses, 'transcript': transcript.output()}
            if phase == 'run' and result.lifecycle_error:
                return {'verdict': 'lifecycle-error', 'evidence': 'lifecycle-error',
                        'output_matches': actual == expected, 'exit_status': statuses,
                        'transcript': transcript.output()}
            if phase == 'run' and len(actual) > len(expected):
                # The limit may have killed the process. Preserve the
                # actual exit status independently of the byte mismatch.
                verdict = 'output-mismatch'
            if verdict != 'pass':
                break
            if phase == 'run' and actual != expected:
                verdict = 'output-mismatch'
    # A pass reaches the end of all three stages with zero exits and byte equality.
    evidence = 'verified-output' if verdict == 'pass' else verdict
    if verdict in ('compile-fail', 'link-fail'):
        diagnostics = result.stderr + '\n' + result.stdout
        if ('internal compiler error:' in diagnostics or
                has_unlocated_process_error(diagnostics, compiler.name, link_stage=verdict == 'link-fail')):
            evidence = 'process-error'
    return {'verdict': verdict, 'evidence': evidence, 'exit_status': statuses, 'transcript': transcript.output()}


def run(root, revision, verified_files, compilers, *, jobs=1, timeout=60, compatibility='spec', emulator=()):
    """Return all case rows. The caller validates the cache and publishes the report."""
    root = root.resolve()
    selected = list(cases(root, revision, verified_files))

    def observe(case):
        return {
            'path': str(case.path), 'sha256': case.sha256, 'expected_output_sha256': case.expected_sha256,
            'tags': case.tags, 'origin': case.origin, 'link_flags': case.link_flags,
            'strict_reference_rejection': case.strict_reference_rejection,
            'compilers': {name: run_one(case, root, compiler, timeout, compatibility, emulator)
                          for name, compiler in compilers.items()},
        }

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        rows = list(pool.map(observe, selected))
    totals = {name: dict(Counter(row['compilers'][name]['verdict'] for row in rows)) for name in compilers}
    evidence_totals = {name: dict(Counter(row['compilers'][name]['evidence'] for row in rows)) for name in compilers}
    return {'suite': 'c-testsuite', 'upstream_revision': revision, 'standard': 'c23',
            'ycxx_compatibility': compatibility, 'case_count': len(rows), 'cases': rows, 'totals': totals,
            'evidence_totals': evidence_totals, 'compilers': {name: compiler.version for name, compiler in compilers.items()}}
