"""Replay a fixed strict-C23 cohort from the authenticated GCC execute inventory."""

from collections import Counter
import hashlib
from pathlib import Path, PurePosixPath
import re
import tempfile

from .transcript import C_SUITE_STREAM_LIMIT, Transcript


EXECUTE_DIRECTORY = PurePosixPath('gcc/testsuite/gcc.c-torture/execute')
EXECUTE_HARNESS = str(EXECUTE_DIRECTORY / 'execute.exp')
EXECUTE_HARNESS_GPL = 'ea232d6bba747ef8b13f4b51f9dc663de0c23831d61ec26463b919ab6c7ddbb2'
REFERENCE_FLAGS = ('-std=c23', '-pedantic-errors', '-O0')
REFERENCE_COMPILERS = ('gcc', 'clang')
DG_DIRECTIVE = re.compile(rb'\{\s*(dg-[A-Za-z-]+)\b')

# These original sources were reviewed in #3599. A changed source needs a
# separate review even when a newer cache authenticates it.
PILOT_SOURCES = {
    '20000113-1.c': 'af68bc3df3e62ae153d40190366af58dbfe6bbdedf2058a217a279c37d3b9ca9',
    '20000121-1.c': '5b93de04401f74c32ca0163f36e2d0c2c517e7fe3b4f0588b7c4f6258ec6a835',
    '20000205-1.c': '51b7890a58802a8e311d7bc2963984358ffafef407f3cace9ca82c68cd6de502',
    '20000217-1.c': '1a8fb6700a78fe49012edb566d677b1efab8b50b55ac49a9c65134d6f8108d8c',
    '20000224-1.c': '073521bd57e46a3da0fb090b442aa08d1545311fb190798d5da0d39a39c6848a',
    '20000225-1.c': '63fdce3542af1e8d094e51b335cd90e2adf0d219141fc1f0a76ea1347c195bc6',
}


def initially_screened(data):
    # Used to group deferrals. Dispatch requires a reviewed source hash.
    return (len(data) <= 1000
            and not re.search(rb'(?m)^\s*#', data)
            and not re.search(rb'\b(?:__\w+|asm|printf|fopen|system|execve|fork|open|syscall)\b', data)
            and bool(re.search(rb'\bint\s+main\s*\(\s*(?:void\s*)?\)', data))
            and (not re.search(rb'\b(?:abort|exit)\s*\(', data)
                 or bool(re.search(rb'\bvoid\s+(?:abort|exit)\s*\(', data))))


def verified_source(source, sha256):
    if source.resolve(strict=True) != source or not source.is_file():
        raise ValueError(f'protected GCC cache path changed: {source}')
    data = source.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha256:
        raise ValueError(f'GCC cache file differs from authenticated inventory: {source}')
    return data


def observe(source, compiler, timeout):
    stages = {}
    if compiler is None:
        return {'verdict': 'tool-unavailable', 'stages': stages}
    compiler = str(compiler)
    transcript = Transcript(split_limit=C_SUITE_STREAM_LIMIT)
    with tempfile.TemporaryDirectory(prefix='ycxx-gcc-torture-reference-') as directory:
        work = Path(directory)
        obj, executable = str(work / 'case.o'), str(work / 'case')
        commands = [('compile', [compiler, *REFERENCE_FLAGS, '-c', str(source), '-o', obj]),
                    ('link', [compiler, obj, '-o', executable]),
                    ('run', [executable])]
        for stage, argv in commands:
            if stage == 'run':
                limit = 65536
                result = transcript.run(stage, argv, cwd=work, timeout=timeout, env={'LC_ALL': 'C'},
                                        combined_limit=limit)
                stages[stage] = {'argv': argv, 'exit': result.status, 'combined_hex': result.combined.hex()}
                if result.lifecycle_error:
                    return {'verdict': 'lifecycle-error', 'stages': stages}
                if len(result.combined) > limit:
                    return {'verdict': 'output-limit', 'stages': stages}
            else:
                result = transcript.run(stage, argv, cwd=work, timeout=timeout)
                stages[stage] = {'argv': argv, 'exit': result.status, 'stdout': result.stdout, 'stderr': result.stderr}
                if result.capture_error:
                    return {'verdict': result.capture_error, 'stage': stage, 'stages': stages}
            if result.status is None:
                return {'verdict': 'timeout', 'stage': stage, 'stages': stages}
            if result.status != 0:
                return {'verdict': f'{stage}-fail', 'stages': stages}
    return {'verdict': 'pass', 'stages': stages}


def run(root, pin, verified_files, *, compilers, timeout=15):
    """Use an authenticated, read-only test cache and the caller's pinned compiler paths."""
    root = root.resolve(strict=True)
    peers = {name: compilers[name] for name in REFERENCE_COMPILERS}
    harness_sha256 = verified_files[EXECUTE_HARNESS]
    attestation = {
        'revision': pin['revision'],
        'archive_sha256': pin['sha256'],
        'inventory_sha256': pin['inventory_sha256'],
        'verified_cache_files': len(verified_files),
        'license_files': {name: verified_files[name] for name in ('COPYING', 'COPYING3')},
        'upstream_execute_harness': {'path': EXECUTE_HARNESS, 'sha256': harness_sha256,
                                     'license': 'GPL-3.0-or-later' if harness_sha256 == EXECUTE_HARNESS_GPL else None},
    }
    direct, nested, support, pending = [], [], [], []
    for relative, checksum in sorted(verified_files.items()):
        path = PurePosixPath(relative)
        if EXECUTE_DIRECTORY not in path.parents:
            continue
        if path.as_posix() != relative or '..' in path.parts:
            raise ValueError(f'invalid GCC execute inventory path: {relative!r}')
        row = {'path': relative, 'sha256': checksum}
        if path.parent != EXECUTE_DIRECTORY:
            nested.append({**row, 'reason': 'separate-nested-harness-or-support'})
            continue
        if path.suffix != '.c':
            support.append({**row, 'reason': 'top-level-harness-or-support'})
            continue
        source = root / path
        data = verified_source(source, checksum)
        directives = sorted({name.decode('ascii') for name in DG_DIRECTIVE.findall(data)})
        row['dg_directives'] = directives
        reviewed = PILOT_SOURCES.get(path.name)
        if directives:
            row['deferred'] = 'upstream-dejagnu-metadata'
        elif reviewed == checksum:
            pending.append((row, source))
        elif reviewed is not None:
            row['deferred'] = 'reviewed-pilot-source-differs'
        elif initially_screened(data):
            row['deferred'] = 'outside-bounded-reference-pilot'
        else:
            row['deferred'] = 'outside-initial-source-screen'
        direct.append(row)

    for row, source in pending:
        reference = row['reference'] = {}
        for peer, compiler in peers.items():
            verified_source(source, row['sha256'])
            reference[peer] = observe(source, compiler, timeout)

    return {
        'suite': 'gcc-c-torture-execute-direct-c-reference-pilot',
        **attestation,
        'reference_scope': list(REFERENCE_FLAGS),
        'compiler_executables': {peer: str(path) if path is not None else None for peer, path in peers.items()},
        'reference_totals': {peer: dict(Counter(row['reference'][peer]['verdict'] for row, _ in pending))
                             for peer in peers},
        'deferral_totals': dict(Counter(row['deferred'] for row in direct if 'deferred' in row)),
        'direct_case_count': len(direct),
        'selected_count': len(pending),
        'nested_file_count': len(nested),
        'support_file_count': len(support),
        'direct_cases': direct,
        'nested_inventory': nested,
        'support_inventory': support,
    }
