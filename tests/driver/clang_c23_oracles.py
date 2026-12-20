"""Replay literal Clang C23 preprocessing expectations from the verified external cache."""

from collections import Counter
from dataclasses import dataclass
import hashlib
from pathlib import Path, PurePosixPath
import re
import tempfile

from .toolchain import DIAG, has_native_frontend_guard, has_unlocated_process_error
from .transcript import C_SUITE_STREAM_LIMIT, Transcript


DIRECTORY = PurePosixPath('clang/test/Preprocessor')
RUN_LINE = re.compile(r'^\s*//\s*RUN:\s*(.*)$')
LIT_CONDITION = re.compile(r'^\s*//\s*((?:REQUIRES|UNSUPPORTED|XFAIL|DEFINE|REDEFINE):.*)$')
STANDARDS = {'-std=c23', '-std=c2x'}
STANDARD_TEXT = re.compile(r'(?<!\S)-std=(?:c23|c2x)(?![\w+.-])')
PREPROCESS_ACTIONS = {'-E', '-Eonly'}
FLAGS = STANDARDS | PREPROCESS_ACTIONS | {
    '-P', '-dM', '-dE', '-triple=x86_64-pc-win32', '--embed-dir=%S', '--embed-dir=%S/Inputs',
}
VERIFY = re.compile(r'-verify(?:=[A-Za-z][A-Za-z0-9_-]*(?:,[A-Za-z][A-Za-z0-9_-]*)*)?\Z')
PREFIX = re.compile(r'[A-Z][A-Z0-9_-]*\Z')
VERIFY_MARKER = re.compile(r'\bexpected-(?:error|warning|remark|note|no-diagnostics)\b')
NO_DIAGNOSTICS_LINE = re.compile(r'^[ \t]*//[ \t]*expected-no-diagnostics[ \t]*$', re.M)


@dataclass(frozen=True)
class Recipe:
    compiler: tuple[str, ...] = ()
    filecheck: tuple[str, ...] = ()
    empty_input: bool = False
    deferred: str = ''


def run_lines(text):
    first = 0
    parts = []
    for number, line in enumerate(text.splitlines(), 1):
        match = RUN_LINE.fullmatch(line)
        if not match:
            continue
        if not parts:
            first = number
        command = match[1].rstrip()
        parts.append(command.removesuffix('\\').rstrip())
        if not command.endswith('\\'):
            yield first, ' '.join(parts), False
            parts = []
    if parts:
        yield first, ' '.join(parts), True


def filecheck_options(words):
    if not words or words[0] != 'FileCheck' or words.count('%s') != 1:
        return None
    if words[1] == '%s':
        options = words[2:]
    elif words[-1] == '%s':
        options = words[1:-1]
    else:
        return None
    if options and options[0] in {'-match-full-lines', '--match-full-lines'}:
        options = options[1:]
    if options and (len(options) != 2 or options[0] not in {'-check-prefix', '--check-prefix'}
                    or not PREFIX.fullmatch(options[1])):
        return None
    return tuple(words[1:])


def classify(command, conditions=(), incomplete=False):
    if conditions:
        return Recipe(deferred='unhandled-lit-conditions')
    if incomplete:
        return Recipe(deferred='unterminated-run-continuation')
    before, pipe, after = command.partition('|')
    words = before.split()
    if not words or words[0] != '%clang_cc1':
        return Recipe(deferred='unhandled-command-wrapper')
    options = words[1:]
    if len(STANDARDS.intersection(options)) != 1:
        return Recipe(deferred='unhandled-language-standard')
    if sum(option in PREPROCESS_ACTIONS for option in options) != 1:
        return Recipe(deferred='non-preprocess-action')
    empty_input = options[-2:] == ['<', '/dev/null']
    if empty_input:
        # The only stdin recipe dumps macros. A fixed empty input path preserves
        # its observable tokens without implementing shell redirection.
        options[-2:] = ['/dev/null']
        if not pipe or '-dM' not in options or '%s' in options or options.count('/dev/null') != 1:
            return Recipe(deferred='unhandled-input-redirection')
    elif options.count('%s') != 1:
        return Recipe(deferred='unhandled-input')
    flags = list(options)
    if '-o' in flags:
        output = flags.index('-o')
        if flags[output:output + 2] != ['-o', '-']:
            return Recipe(deferred='unhandled-output')
        del flags[output:output + 2]
    flags.remove('/dev/null' if empty_input else '%s')
    verify = [flag for flag in flags if VERIFY.fullmatch(flag)]
    if (any(flag not in FLAGS and flag not in verify for flag in flags)
            or sum(flag in STANDARDS for flag in flags) != 1):
        return Recipe(deferred='unhandled-compiler-options')
    if not pipe:
        if len(verify) != 1:
            return Recipe(deferred='unhandled-expectation')
        return Recipe(tuple(options), empty_input=empty_input)
    check = filecheck_options(after.split())
    if check is None or verify:
        return Recipe(deferred='unhandled-filecheck-pipeline')
    return Recipe(tuple(options), check, empty_input)


def cases(root, verified_files):
    for relative, checksum in sorted(verified_files.items()):
        path = PurePosixPath(relative)
        if path.parent != DIRECTORY or path.suffix != '.c':
            continue
        source = root / path
        if source.resolve(strict=True) != source:
            raise ValueError(f'protected Clang cache path changed: {relative}')
        data = source.read_bytes()
        if hashlib.sha256(data).hexdigest() != checksum:
            raise ValueError(f'Clang cache file differs from authenticated inventory: {relative}')
        text = data.decode('utf-8', errors='replace')
        commands = tuple(run_lines(text))
        selected = [entry for entry in commands if STANDARD_TEXT.search(entry[1])]
        if not selected:
            continue
        conditions = tuple(match[1] for line in text.splitlines() if (match := LIT_CONDITION.fullmatch(line)))
        yield relative, checksum, conditions, len(commands) - len(selected), selected


def observe_command(recipe, source, command, filecheck, timeout, *, native=False, expect_no_diagnostics=False):
    if recipe.filecheck and not filecheck:
        return {'verdict': 'tool-unavailable', 'reason': 'FileCheck unavailable'}
    transcript = Transcript(split_limit=C_SUITE_STREAM_LIMIT)
    with tempfile.TemporaryDirectory(prefix='ycxx-clang-c23-') as directory:
        work = Path(directory)
        output = work / 'preprocess.out'
        preprocessed = transcript.run('preprocess', command, cwd=work, timeout=timeout,
                                      raw_stdout_to=output if recipe.filecheck else None)
        report = {'preprocess_exit': preprocessed.status}
        if preprocessed.capture_error:
            verdict = preprocessed.capture_error
        elif preprocessed.status is None:
            verdict = 'timeout'
        elif preprocessed.status != 0:
            verdict = ('mismatch' if not recipe.filecheck and preprocessed.status == 1
                       and DIAG.search(preprocessed.stderr) else 'process-error')
            if native and preprocessed.status == 1:
                errors = preprocessed.stderr
                if 'internal compiler error:' in errors or has_unlocated_process_error(errors, 'ycxx'):
                    report['evidence'] = 'process-error'
                elif has_native_frontend_guard(errors, 'ycxx'):
                    report['evidence'] = 'frontend-guard'
        elif not recipe.filecheck:
            verdict = 'mismatch' if expect_no_diagnostics and preprocessed.stderr else 'pass'
        else:
            # Only hand FileCheck a complete snapshot of this command.
            # A filesystem failure must not lose this row or abort the suite.
            try:
                with output.open('rb') as raw:
                    data = raw.read(C_SUITE_STREAM_LIMIT + 1)
                digest = hashlib.sha256(data).hexdigest()
                if len(data) > C_SUITE_STREAM_LIMIT or preprocessed.snapshot_sha256 != digest:
                    raise OSError('stdout snapshot differs from captured bytes')
            except OSError as error:
                transcript.note(f'[preprocess: cannot verify stdout snapshot: {error}]')
                verdict = 'process-error'
            else:
                report['preprocessed_sha256'] = digest
                check = [filecheck, *(str(source) if word == '%s' else word for word in recipe.filecheck),
                         f'--input-file={output}']
                verified = transcript.run('FileCheck', check, cwd=work, timeout=timeout)
                report['filecheck_exit'] = verified.status
                verdict = verified.capture_error or {
                    None: 'timeout', 0: 'pass', 1: 'mismatch'
                }.get(verified.status, 'process-error')
        if native and verdict in ('output-limit', 'lifecycle-error', 'process-error'):
            report.setdefault('evidence', verdict)
    return {**report, 'verdict': verdict, 'transcript': transcript.output()}


def operands(options, source):
    return [str(source) if word == '%s' else word.replace('%S', str(source.parent)) for word in options]


def preprocessing_options(recipe, source):
    if recipe.filecheck:
        return recipe.compiler
    # DECISIONS §2.4. Neither compiler should interpret borrowed
    # diagnostic patterns. Only test for success with empty stderr.
    if '-verify' not in recipe.compiler:
        return None
    text = source.read_text(encoding='utf-8', errors='replace')
    if VERIFY_MARKER.findall(text) != ['expected-no-diagnostics']:
        return None
    # Without running a diagnostic verifier, only the leading, unspliced
    # comment block is known to be active before any directives or tokens.
    for line in text.split('\n'):
        if NO_DIAGNOSTICS_LINE.fullmatch(line):
            return tuple(word for word in recipe.compiler if word != '-verify')
        content = line.strip(' \t')
        if content and (not content.startswith('//') or content.endswith('\\')):
            break
    return None


def observe(recipe, source, clang, filecheck, timeout):
    if recipe.deferred:
        return {'verdict': 'deferred', 'reason': recipe.deferred}
    if not clang:
        return {'verdict': 'tool-unavailable', 'reason': 'clang unavailable'}
    options = preprocessing_options(recipe, source)
    if options is None:
        return {'verdict': 'unsupported', 'reason': 'requires Clang diagnostic verification'}
    return observe_command(recipe, source, [clang, '-cc1', *operands(options, source)], filecheck, timeout,
                           expect_no_diagnostics=not recipe.filecheck)


def observe_ycxx(recipe, source, compiler, filecheck, timeout, compatibility, *, reference_passed):
    if recipe.deferred:
        return {'verdict': 'deferred', 'reason': recipe.deferred}
    if compiler is None:
        return {'verdict': 'unsupported', 'reason': 'no native compiler configured for this adapter'}
    if not compiler.available:
        return {'verdict': 'tool-unavailable', 'reason': compiler.why_missing}
    if compiler.standard != 'c23':
        return {'verdict': 'unsupported', 'reason': 'compiler is configured for a different standard'}
    if reason := compiler.lacks('c23-preprocess'):
        return {'verdict': 'unsupported', 'reason': reason}
    if '-triple=x86_64-pc-win32' in recipe.compiler:
        return {'verdict': 'unsupported', 'reason': 'native Windows target required by the recipe'}

    expect_no_diagnostics = not recipe.filecheck
    options = preprocessing_options(recipe, source)
    if options is None:
        return {'verdict': 'unsupported', 'reason': 'requires Clang diagnostic verification'}
    if expect_no_diagnostics and not reference_passed:
        return {'verdict': 'unsupported', 'reason': 'reference did not verify the no-diagnostics assertion'}
    command = [compiler.exe, f'-fcompat={compatibility}', *compiler.target_flags]
    if recipe.empty_input:
        command += ['-x', 'c']
    command += operands(options, source)
    result = observe_command(recipe, source, command, filecheck, timeout, native=True,
                             expect_no_diagnostics=expect_no_diagnostics)
    if result['verdict'] == 'pass':
        result['evidence'] = 'verified-acceptance' if expect_no_diagnostics else 'verified-output'
    return result


def run(root, revision, verified_files, *, clang, filecheck=None, timeout=60, ycxx=None, compatibility='spec'):
    """Report explicit C23/C2x RUNs, preserving deferrals and the upstream lines.

    The caller authenticates the cache and provides the pinned reference tools.
    """
    root = root.resolve()
    rows = []
    sources = []
    for relative, checksum, conditions, other_profiles, selected in cases(root, verified_files):
        sources.append({'path': relative, 'sha256': checksum, 'conditions': conditions,
                        'other_profile_runs': other_profiles})
        for line, command, incomplete in selected:
            recipe = classify(command, conditions, incomplete)
            result = observe(recipe, root / relative, clang, filecheck, timeout)
            native = observe_ycxx(recipe, root / relative, ycxx, filecheck, timeout, compatibility,
                                  reference_passed=result['verdict'] == 'pass')
            native.setdefault('evidence', native['verdict'])
            rows.append({'path': relative, 'line': line, 'upstream_run': command,
                         'expectation': ('FileCheck' if recipe.filecheck else 'verify') if not recipe.deferred else None,
                         'empty_macro_input': recipe.empty_input, 'reference': result, 'ycxx': native})
    return {'suite': 'clang-c23-preprocessor', 'upstream_revision': revision,
            'source_count': len(sources), 'run_count': len(rows), 'sources': sources, 'runs': rows,
            'other_profile_runs': sum(source['other_profile_runs'] for source in sources),
            'reference_totals': dict(Counter(row['reference']['verdict'] for row in rows)),
            'deferrals': dict(Counter(row['reference']['reason'] for row in rows
                                      if row['reference']['verdict'] == 'deferred')),
            'ycxx_totals': dict(Counter(row['ycxx']['verdict'] for row in rows)),
            'evidence_totals': {'ycxx': dict(Counter(row['ycxx']['evidence'] for row in rows))}}
