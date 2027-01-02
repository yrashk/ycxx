"""Running one test of each kind (docs/TESTING.md, "Test kinds").

  accept       must compile (-fsyntax-only), with no error
  reject       must be rejected with errors exactly at the `//!` markers' locations (wording is
               never compared)
               (either, with `//! warning` markers: warnings exactly at those, too)
  preprocess   -E output equal to the draft's PP-EXPECT tokens, or to the oracle's output
  run          builds and runs; exit status and, when given, stdout
  diff         the compiler under test agrees with Clang 23 and GCC 16 on the verdict, the
               program's behaviour or -E output; the oracles must agree with each other
  incremental  a base state plus edits; each state's incremental result equals a cold run
               (tests/driver/incremental.py)

execute() returns (result code, transcript, steps). Codes are lit's: PASS, FAIL, XFAIL, XPASS,
UNSUPPORTED, UNRESOLVED (the test itself is malformed, or the oracles disagree), TIMEOUT.
"""
import difflib, os, re, shutil, subprocess, sys
from dataclasses import dataclass, replace
from pathlib import Path

from . import incremental, pp_tokens, toolchain
from .discover import Test, c23_peers, directives_of, kind_of, markers_in
from .transcript import Transcript


class Unsupported(Exception): pass
class Unresolved(Exception): pass
class Failed(Exception): pass
class Crashed(Failed): pass  # never expected: an XFAIL does not cover a crash
class TimedOut(Exception): pass


@dataclass
class Ctx:
    repo: Path
    cut: toolchain.Compiler      # the compiler under test
    compilers: dict              # name -> Compiler
    oracle: str                  # default oracle of preprocess tests
    work: Path                   # build/test-work
    timeout: int
    host: str = toolchain.HOST   # the target's host name (tools/test --target), for features and XFAILs
    emulator: tuple = ()         # runs a cross target's programs (tools/test --emulator)

    c23_compat: str | None = None

    @property
    def platform(self):
        return self.host.split('-', 1)[0]


KIND_FEATURE = {'accept': 'syntax', 'reject': 'syntax', 'preprocess': 'preprocess', 'run': 'run'}


def run(tr, step, cmd, timeout, **kw):
    r = tr.run(step, cmd, timeout=timeout, **kw)
    if r.status is None:
        raise TimedOut(f'{step} timed out after {timeout}s')
    return r


def crashed(status):
    """A signal or an exit status other than 0 and 1: an internal error, never a verdict."""
    return status is not None and (status < 0 or status > 1)


def need(compiler, feature):
    why = compiler.lacks(feature)
    if why:
        raise Unsupported(why)


def rel(ctx, path):
    r = os.path.relpath(path, ctx.repo)
    return str(path) if r.startswith('..') else r


# --- accept / reject --------------------------------------------------------------------------

def expected_errors(files, severity='error', *, compiler=None, pp_literals=False, standard='c++26'):
    """{(realpath, line, col or None)} from the `//!` markers of files (paths)."""
    return {(os.path.realpath(f), line, col) for f in files
            for line, col in markers_in(Path(f).read_text(encoding='utf-8', errors='replace'),
                                        severity, compiler=compiler, pp_literals=pp_literals, standard=standard)}


def warning_problems(ctx, r, expected, cwd):
    """With `//! warning` markers, the warnings must be exactly at them, as errors at `//! error`
    markers; a test without them does not look at warnings."""
    actual = toolchain.errors_in(r.stdout + r.stderr, cwd, toolchain.WARNING)
    show = lambda f, l, c: f'{rel(ctx, f)}:{l}' + (f':{c}' if c else '')
    problems = []
    for f, l, c in sorted(expected, key=lambda e: (e[0], e[1], e[2] or 0)):
        if not any(af == f and al == l and (c is None or ac == c) for af, al, ac in actual):
            problems.append(f'expected a warning at {show(f, l, c)}: none reported')
    for af, al, ac in actual:
        if not any(f == af and l == al and (c is None or c == ac) for f, l, c in expected):
            problems.append(f'unexpected warning at {show(af, al, ac)}')
    return problems, actual


QUOTED_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
ANGLED_INCLUDE = re.compile(r'^\s*#\s*include\s*<([^>]+)>', re.M)


def include_dirs(flags):
    """The directories of `-I dir`, `-Idir`, `-isystem dir` and `-isystemdir` in flags."""
    dirs, flags = [], list(flags)
    for i, f in enumerate(flags):
        for opt in ('-isystem', '-I'):
            if f.startswith(opt):
                d = f[len(opt):] or (flags[i + 1] if i + 1 < len(flags) else '')
                if d:
                    dirs.append(d)
                break
    return dirs


def with_headers(path, flags=()):
    """The test file and the existing headers it includes: with `#include "..."`, relative to it,
    and with `#include <...>`, in an include directory of its FLAGS (relative to it). Their `//!`
    markers expect errors located in the header."""
    files = [path]
    text = Path(path).read_text(encoding='utf-8', errors='replace')
    for name in QUOTED_INCLUDE.findall(text):
        h = Path(path).parent / name
        if h.is_file():
            files.append(h)
    for name in ANGLED_INCLUDE.findall(text):
        for d in include_dirs(flags):
            h = Path(path).parent / d / name
            if h.is_file():
                files.append(h)
                break
    return files


def verdict_problems(ctx, r, expected, cwd):
    """What is wrong with a syntax run r given the expected error locations ([] when right)."""
    actual = toolchain.errors_in(r.stdout + r.stderr, cwd)
    show = lambda f, l, c: f'{rel(ctx, f)}:{l}' + (f':{c}' if c else '')
    problems = []
    if crashed(r.status):
        problems.append(f'crashed (exit {r.status}): a rejection is exit 1 with diagnostics')
    for f, l, c in sorted(expected, key=lambda e: (e[0], e[1], e[2] or 0)):
        if not any(af == f and al == l and (c is None or ac == c) for af, al, ac in actual):
            problems.append(f'expected an error at {show(f, l, c)}: none reported')
    for af, al, ac in actual:
        if not any(f == af and l == al and (c is None or c == ac) for f, l, c in expected):
            problems.append(f'unexpected error at {show(af, al, ac)}')
    if expected and r.status == 0:
        problems.append('accepted (exit 0), expected to be rejected')
    if not expected and r.status != 0 and not actual:
        problems.append(f'exit {r.status} without an error diagnostic')
    if expected and r.status != 0 and not actual:
        problems.append(f'rejected (exit {r.status}) but no "file:line:col: error:" diagnostic to locate')
    return problems, actual


def lower_proposals(test, ctx, tr, flags, timeout, work):
    """An oracle has no `-fproposal=`: `ycxx rewrite --keep-lines` lowers the test into C++26
    that the oracle compiles with ycxx's support headers (docs/design/p2688-match.md). The
    rewritten file keeps the test's lines and names it in `#line` directives, so error markers
    and diagnostics stay where they were. Returns (source, flags) for the compiler under test,
    and the rewriter's output when it reported errors (they count as the compiler's)."""
    wanted = [f for f in flags if f.startswith('-fproposal=')]
    if not wanted or ctx.cut.name not in toolchain.ORACLES:
        return test.path, flags, None
    ycxx = ctx.compilers['ycxx']
    if not ycxx.available:
        raise Unsupported(f'lowering {" ".join(wanted)} needs ycxx ({ycxx.why_missing})')
    out = Path(work) / test.path.name
    r = run(tr, 'ycxx rewrite', [ycxx.exe, 'rewrite', '--keep-lines', *wanted, str(test.path), '-o', str(out)], timeout,
            cwd=test.path.parent)
    if crashed(r.status):
        raise Failed(f'ycxx rewrite crashed (exit {r.status})')
    d = run(tr, 'ycxx rewrite --print-support-dir', [ycxx.exe, 'rewrite', '--print-support-dir'], timeout)
    support = d.stdout.strip()
    rest = [f for f in flags if not f.startswith('-fproposal=')]
    extra = ['-iquote', str(test.path.parent), '-I', support]
    if ctx.cut.name == 'gcc':
        extra.append('-freflection')
    return out, [*extra, *rest], (r if r.status != 0 else None)


def draft_companion(test, name, directive, suffix='.cpp'):
    if not re.fullmatch(rf'[A-Za-z0-9_.-]+{re.escape(suffix)}', name):
        raise Unresolved(f'{directive} must name a sibling {suffix} basename: {name!r}')
    path = test.path.with_name(name)
    if kind_of(path) or not path.is_file() or path.resolve().parent != test.path.parent.resolve():
        raise Unresolved(f'{directive} must name an existing companion source: {name!r}')
    return path


def draft_parts(test):
    parts = []
    for name in test.directives['DRAFT-PART']:
        path = draft_companion(test, name, 'DRAFT-PART')
        if path in parts:
            raise Unresolved(f'duplicate DRAFT-PART: {name!r}')
        parts.append(path)
    return parts


def verify_diagnostics(ctx, tr, expected, warnings, r, cwd):
    problems, actual = verdict_problems(ctx, r, expected, cwd)
    tr.check(f'{len(expected)} error location(s) expected, {len(actual)} error(s) reported')
    if warnings:
        more, actual = warning_problems(ctx, r, warnings, cwd)
        tr.check(f'{len(warnings)} warning location(s) expected, {len(actual)} warning(s) reported')
        problems += more
    return problems


def run_verify(test, ctx, tr, flags, timeout, work=None):
    need(ctx.cut, 'syntax')
    group = 'DRAFT-PART' in test.directives
    paths = draft_parts(test) if group else [test.path]
    parts, needs_error = [], False
    for path in paths:
        src, local_flags, failed = (lower_proposals(replace(test, path=path), ctx, tr, flags, timeout, work)
                                    if work else (path, flags, None))
        files = with_headers(path, local_flags)
        expected = expected_errors(files, compiler=ctx.cut.name)
        needs_error |= bool(expected)
        parts.append((path, src, local_flags, failed, expected, expected_errors(files, 'warning')))

    if test.kind == 'accept' and needs_error:
        raise Unresolved(f'an accept test has //! error markers (make it a .reject{test.path.suffix})')
    if test.kind == 'reject' and not needs_error:
        raise Unresolved('a reject test needs at least one //! error marker: where must it fail?')

    problems, any_crash = [], False
    for path, src, local_flags, failed, expected, warnings in parts:
        step = f'syntax {path.name}' if group else 'syntax'
        r = failed or run(tr, step, ctx.cut.syntax(src, local_flags), timeout, cwd=path.parent)
        part_problems = verify_diagnostics(ctx, tr, expected, warnings, r, path.parent)
        problems.extend(f'{path.name}: {p}' if group else p for p in part_problems)
        any_crash |= crashed(r.status)
    if problems:
        raise (Crashed if any_crash else Failed)('; '.join(problems))


# --- ordered draft translation units --------------------------------------------------------

MODULE_COMPONENTS = r'[A-Za-z_][A-Za-z_0-9]*(?:\.[A-Za-z_][A-Za-z_0-9]*)*'
MODULE_NAME = re.compile(rf'{MODULE_COMPONENTS}(?::{MODULE_COMPONENTS})?')


CXX_ONLY_DIRECTIVES = {'DRAFT-PART', 'DRAFT-DIAGNOSTICS', 'DRAFT-PP-IMPORTS', 'PP-MODULES'}


def draft_units(test):
    units, paths, modules = [], set(), set()
    for spec in test.directives['DRAFT-UNIT']:
        fields = spec.split()
        if not 1 <= len(fields) <= 2:
            raise Unresolved(f'DRAFT-UNIT expects a source and an optional module name or header role: {spec!r}')
        module = fields[1] if len(fields) == 2 else None
        if test.standard == 'c23' and module not in (None, '@include'):
            raise Unresolved(f'C23 DRAFT-UNIT expects a .c source or a textual header with @include: {spec!r}')
        header = module in ('@include', '@header')
        source_suffix = '.c' if test.standard == 'c23' else '.cpp'
        companion = draft_companion(test, fields[0], 'DRAFT-UNIT', '.h' if header else source_suffix)
        if test.standard == 'c23' and companion.is_symlink():
            kind = '.h textual header' if header else '.c source'
            raise Unresolved(f'C23 DRAFT-UNIT must name a {kind} directly: {fields[0]!r}')
        path = companion.resolve()
        if path in paths:
            raise Unresolved(f'duplicate DRAFT-UNIT source: {fields[0]!r}')
        paths.add(path)
        if module and not header:
            if not MODULE_NAME.fullmatch(module) or module in modules:
                raise Unresolved(f'invalid or duplicate DRAFT-UNIT module name: {module!r}')
            modules.add(module)
        units.append((path, module))
    return units


def c23_ordered_inputs(path, directives):
    """Use the native driver's direct sibling checks for C23 manifests."""
    if 'DRAFT-UNIT' not in directives:
        return []
    incompatible = CXX_ONLY_DIRECTIVES | {'PEER', 'PEER-WITH'}
    if kind_of(path) != 'run' or incompatible & directives.keys() or has_pp_expectations(directives):
        raise ValueError(f'invalid ordered C23 run: {path}')
    try:
        units = draft_units(Test(path.name, path, 'own', 'run', directives))
    except Unresolved as error:
        raise ValueError(f'{path}: {error}') from error
    if not any(role is None for _, role in units):
        raise ValueError(f'no C translation units: {path}')
    return units


def defer_draft_errors(test, errors_by_path, compiler):
    order = {path: i for i, path in enumerate(errors_by_path)}
    assigned = set()
    deferred = {}
    for spec in test.directives['DRAFT-DIAGNOSTICS']:
        fields = spec.split()
        if len(fields) not in (2, 3) or (len(fields) == 3 and fields[2] not in toolchain.ORACLES):
            raise Unresolved(f'DRAFT-DIAGNOSTICS expects a reporting unit, earlier source, and optional oracle: {spec!r}')
        step, source = (draft_companion(test, name, 'DRAFT-DIAGNOSTICS').resolve() for name in fields[:2])
        if step not in order or source not in order or order[source] >= order[step]:
            raise Unresolved(f'DRAFT-DIAGNOSTICS needs a DRAFT-UNIT and an earlier DRAFT-UNIT: {spec!r}')
        oracle = fields[2] if len(fields) == 3 else None
        if (source, oracle) in assigned:
            raise Unresolved(f'DRAFT-DIAGNOSTICS assigns {source.name} to more than one step')
        assigned.add((source, oracle))
        if oracle is not None and oracle != compiler:
            continue
        own_errors = deferred.setdefault(source, {error for error in errors_by_path[source] if error[0] == str(source)})
        errors_by_path[step].update(own_errors)
    for source, own_errors in deferred.items():
        errors_by_path[source].difference_update(own_errors)


def run_draft_units(test, ctx, tr, flags, timeout, work):
    need(ctx.cut, KIND_FEATURE[test.kind])
    work = work.resolve()
    markers = {'pp_literals': test.standard == 'c23', 'standard': test.standard}
    units = []
    source_files = set()
    for path, module in draft_units(test):
        if module == '@include':
            continue
        files = with_headers(path, flags)
        source_files.update(files)
        units.append((path, module, expected_errors(files, compiler=ctx.cut.name, **markers),
                      expected_errors(files, 'warning', **markers)))
    if not any(module != '@header' for _, module, _, _ in units):
        raise Unresolved('DRAFT-UNIT needs a source translation unit')
    if 'DRAFT-DIAGNOSTICS' in test.directives:
        defer_draft_errors(test, {path: errors for path, _, errors, _ in units}, ctx.cut.name)
    has_error_marker = any(errors for _, _, errors, _ in units)
    if test.kind == 'reject' and not has_error_marker:
        has_error_marker = any(expected_errors(source_files, compiler=name)
                               for name in ctx.compilers if name != ctx.cut.name)
    if has_error_marker != (test.kind == 'reject'):
        raise Unresolved('DRAFT-UNIT error markers must agree with the test kind')

    cut = ctx.cut
    lacks_header_units = cut.name == 'ycxx' and any(module == '@header' for _, module, _, _ in units)
    compile_flags = flags
    if any(module for _, module, _, _ in units):
        if cut.name == 'clang':
            compile_flags = [*flags, f'-fprebuilt-module-path={work}']
        elif cut.name == 'gcc':
            compile_flags = [*flags, '-fmodules']
    objects = []
    for path, module, expected, warnings in units:
        is_header = module == '@header'
        if is_header and lacks_header_units:
            # The compiler checks the module source and import itself. It has no header-unit build option yet.
            continue
        obj = work / (path.stem + '.o')
        pcm = None
        if is_header:
            options = ['-fmodule-header=user', '-x', 'c++-header']
            if cut.name == 'clang':
                headers = work / 'headers'
                headers.mkdir(exist_ok=True)
                pcm = headers / (path.name + '.pcm')
        elif module and cut.name == 'clang':
            pcm = work / (module.replace(':', '-') + '.pcm')
            options = ['-x', 'c++-module', '--precompile']
        else:
            options = ['-c']
        step = f'compile {path.name}'
        cwd = path.parent if test.standard == 'c23' else work
        r = run(tr, step, cut.build(path, pcm or obj, [*compile_flags, *options]), timeout, cwd=cwd)
        problems = verify_diagnostics(ctx, tr, expected, warnings, r, cwd)
        if problems:
            raise (Crashed if crashed(r.status) else Failed)(f'{path.name}: ' + '; '.join(problems))
        if expected:
            continue
        if is_header:
            if pcm:
                artifact = pcm
            else:
                artifact = work / 'gcm.cache' / path.relative_to(path.anchor).with_suffix('.h.gcm')
            if not artifact.is_file():
                raise Unresolved(f'{step} did not produce its header unit')
            if pcm:
                compile_flags = [*compile_flags, f'-fmodule-file={pcm}']
            continue
        if pcm:
            if not pcm.is_file():
                raise Unresolved(f'{step} did not produce its module interface')
            if test.kind != 'run':
                continue
            r = run(tr, f'assemble {path.name}', cut.build(pcm, obj, [*compile_flags, '-c']), timeout, cwd=work)
            if r.status != 0:
                raise (Crashed if crashed(r.status) else Failed)(f'{path.name}: object compilation failed (exit {r.status})')
        if not obj.is_file():
            raise Unresolved(f'{step} did not produce an object')
        if module and cut.name == 'ycxx' and ':' not in module:
            artifact = work / (module + '.ycmi')
            previous_error = tr.first_error
            r = run(tr, f'precompile {path.name}', cut.build(path, artifact, [*compile_flags, '--precompile']),
                    timeout, cwd=work)
            if r.status == 0:
                if not artifact.is_file():
                    raise Unresolved(f'precompile {path.name} did not produce its module interface')
                compile_flags = [*compile_flags, f'-fmodule-file={module}={artifact}']
            elif r.status == 1 and r.stderr.count(': error: ') == 1 and any(line.endswith((
                    ': error: precompiling requires an import-free primary module interface with supported exports',
                    ': error: precompiling requires a primary module interface with supported exports and compiled dependencies'))
                    for line in r.stderr.splitlines()):
                # Object compilation still observes the source semantics for this projection.
                tr.first_error = previous_error
            else:
                raise (Crashed if crashed(r.status) else Failed)(
                    f'{path.name}: interface compilation failed (exit {r.status})')
        if module and cut.name == 'gcc' and not (work / 'gcm.cache' / (module.replace(':', '-') + '.gcm')).is_file():
            raise Unresolved(f'{step} did not produce the declared module {module}')
        objects.append(obj)

    if lacks_header_units:
        raise Failed('ycxx has no header-unit build option')
    if test.kind == 'run':
        if not objects:
            raise Unresolved('DRAFT-UNIT run needs an object to link')
        exe = work / f'{cut.name}.out'
        # Compiler.build places its input after flags. Keep the declared C link order.
        link_inputs = objects if test.standard == 'c23' else [*objects[1:], objects[0]]
        cwd = test.path.parent.resolve() if test.standard == 'c23' else work
        r = run(tr, 'link', cut.build(link_inputs[-1], exe, [*flags, *link_inputs[:-1]]), timeout, cwd=cwd)
        if r.status != 0:
            raise (Crashed if crashed(r.status) else Failed)(f'link failed (exit {r.status})')
        r = run(tr, 'run', [*ctx.emulator, exe], timeout, cwd=work)
        if r.status < 0:
            raise Crashed(f'program terminated by signal {-r.status}')
        verify_run(test, tr, r.status, r.stdout)


# --- preprocess -------------------------------------------------------------------------------

def normalize_pp(text, exact=False):
    """-E output for comparison: without line markers and blank lines, each line's whitespace
    runs collapsed to one space (Clang and GCC space tokens differently); `exact` keeps all but
    the line markers."""
    out = []
    for line in text.splitlines():
        s = line.strip()
        if s.startswith('#') and (s[1:].lstrip()[:1].isdigit() or s[1:].lstrip().startswith('line ')):
            continue
        if exact:
            out.append(line)
        elif s:
            out.append(' '.join(s.split()))
    return out


def preprocess_run(c, test, tr, flags, timeout, work, *, source=None):
    out = work / f'{c.name}-{test.path.name}.i'
    return run(tr, f'{c.name} -E {test.path.name}', c.preprocess(source or test.path, flags), timeout,
               cwd=test.path.parent, stdout_to=out)


def preprocessed(c, test, ctx, tr, flags, timeout, work, exact):
    r = preprocess_run(c, test, tr, flags, timeout, work)
    if test.standard == 'c23' and not exact:
        return r.status, pp_tokens.spellings(r.stdout, preprocessed=True, standard=test.standard)
    return r.status, normalize_pp(r.stdout, exact)


def diff_lines(a, b, an, bn, limit=60):
    d = list(difflib.unified_diff(a, b, an, bn, lineterm='', n=2))
    return '\n'.join(d[:limit]) + (f'\n... ({len(d) - limit} more diff lines)' if len(d) > limit else '')


def run_preprocess(test, ctx, tr, flags, timeout, work):
    need(ctx.cut, 'preprocess')
    modules = 'PP-MODULES' in test.directives
    ordered = 'DRAFT-UNIT' in test.directives
    grouped = 'DRAFT-PART' in test.directives
    observes = has_pp_expectations(test.directives)
    if observes and (ordered or grouped):
        raise Unresolved('each preprocessing companion needs its own PP-EXPECT')
    if observes and 'PP-EXPECT' not in test.directives:
        raise Unresolved('an oracle PP-EXPECT needs a default PP-EXPECT')
    if modules and ctx.cut.name == 'gcc':
        flags = [*flags, '-fmodules']
    if ordered:
        if not modules:
            raise Unresolved('ordered preprocessing needs PP-MODULES and per-unit PP-EXPECT')
        run_ordered_preprocess(test, ctx, tr, flags, timeout, work.resolve())
        return
    if grouped:
        for path in draft_parts(test):
            directives = directives_of(path.read_text(encoding='utf-8'))
            if 'PP-EXPECT' not in directives:
                raise Unresolved(f'{path.name}: a preprocessing part needs PP-EXPECT')
            part = replace(test, path=path, directives=directives)
            run_pp_expected(part, ctx, tr, flags, timeout, work, modules)
        return
    if 'PP-EXPECT' in test.directives:
        run_pp_expected(test, ctx, tr, flags, timeout, work, modules)
        return
    if modules:
        raise Unresolved('PP-MODULES needs PP-EXPECT or preprocessing parts')
    oracle = ctx.compilers.get(test.one('ORACLE', ctx.oracle))
    if oracle is None:
        raise Unresolved(f'unknown ORACLE {test.one("ORACLE")}')
    need(oracle, 'preprocess')
    exact = test.one('PP-COMPARE') == 'exact'
    st, mine = preprocessed(ctx.cut, test, ctx, tr, flags, timeout, work, exact)
    ost, theirs = preprocessed(oracle, test, ctx, tr, flags, timeout, work, exact)
    if ost != 0:
        raise Unresolved(f'the oracle {oracle.name} failed to preprocess it (exit {ost})')
    if st != 0:
        raise Failed(f'{ctx.cut.name} -E exit {st}')
    if test.standard == 'c23' and not exact:
        tr.check(f'-E output vs {oracle.name}: {len(mine)} and {len(theirs)} C23 preprocessing tokens')
    else:
        tr.check(f'-E output vs {oracle.name}: {len(mine)} and {len(theirs)} lines'
                 f' ({"exact" if exact else "normalized whitespace, no line markers"})')
    if mine != theirs:
        tr.note(diff_lines(theirs, mine, oracle.name, ctx.cut.name))
        raise Failed(f'-E output differs from {oracle.name}')


def has_pp_expectations(directives):
    return any(key.startswith('PP-EXPECT') for key in directives)


def ordered_pp_imports(test, units):
    order = {path.name: n for n, (path, module) in enumerate(units) if module != '@include'}
    providers = {path.name for path, module in units if module and module != '@include'}
    imports = {}
    for spec in test.directives.get('DRAFT-PP-IMPORTS', []):
        fields = spec.split()
        if len(fields) < 2:
            raise Unresolved(f'DRAFT-PP-IMPORTS needs a source and at least one provider: {spec!r}')
        source, *dependencies = fields
        if (source not in order or source in imports or len(set(dependencies)) != len(dependencies)
                or any(dep not in providers or order[dep] >= order[source] for dep in dependencies)):
            raise Unresolved(f'DRAFT-PP-IMPORTS needs a unique source and earlier providers: {spec!r}')
        imports[source] = dependencies
    return imports


def build_pp_provider(cut, tr, path, module, flags, timeout, work):
    header = module == '@header'
    if header:
        options = ['-fmodule-header=user', '-x', 'c++-header']
    elif cut.name == 'clang':
        options = ['-x', 'c++-module', '--precompile']
    else:
        options = ['-c']
    filename = path.name + '.pcm' if header else module.replace(':', '-') + '.pcm'
    artifact = work / filename if cut.name == 'clang' else work / (path.name + '.o')
    r = run(tr, f'prepare {path.name}', cut.build(path.name, artifact, [*flags, *options]), timeout, cwd=work)
    if r.status != 0:
        raise (Crashed if crashed(r.status) else Failed)(f'{path.name}: provider preparation failed (exit {r.status})')
    if cut.name == 'clang':
        if not artifact.is_file():
            raise Unresolved(f'{path.name} did not produce its module artifact')
        mapping = artifact if header else f'{module}={artifact}'
        return f'-fmodule-file={mapping}'
    name = f',/{path.name}.gcm' if header else module.replace(':', '-') + '.gcm'
    if not (work / 'gcm.cache' / name).is_file():
        raise Unresolved(f'{path.name} did not produce its module artifact')


def run_ordered_preprocess(test, ctx, tr, flags, timeout, work):
    units = draft_units(test)
    imports = ordered_pp_imports(test, units)
    steps = []
    for original, module in units:
        path = work / original.name
        shutil.copyfile(original, path)
        directives = directives_of(path.read_text(encoding='utf-8'))
        observes = 'PP-EXPECT' in directives
        if not observes and has_pp_expectations(directives):
            raise Unresolved(f'{original.name}: an oracle PP-EXPECT needs a default PP-EXPECT')
        if observes and path.suffix != '.cpp':
            raise Unresolved(f'{original.name}: use a C++ source companion for a preprocessing observation')
        if module is None and not observes:
            raise Unresolved(f'{original.name}: an ordered preprocessing source needs PP-EXPECT')
        steps.append((replace(test, path=path, directives=directives), module, observes))
    if not any(observes for _, _, observes in steps):
        raise Unresolved('ordered preprocessing needs at least one source with PP-EXPECT')

    cut = ctx.cut
    if cut.name in toolchain.ORACLES:
        flags = [*flags, '-pedantic-errors']
    if cut.name == 'clang':
        flags = [*flags, '-Wno-experimental-header-units']
    artifacts = {}
    for step, module, observes in steps:
        path = step.path
        step_flags = flags
        if cut.name == 'clang':
            step_flags = [*flags, *(artifacts[dep] for dep in imports.get(path.name, ()))]
        if observes:
            run_pp_expected(step, ctx, tr, step_flags, timeout, work, True, source=path.name)
        if module and module != '@include' and cut.name in toolchain.ORACLES:
            artifacts[path.name] = build_pp_provider(cut, tr, path, module, step_flags, timeout, work)


def run_pp_expected(test, ctx, tr, flags, timeout, work, modules, *, source=None):
    r = preprocess_run(ctx.cut, test, tr, flags, timeout, work, source=source)
    files = with_headers(test.path, flags)
    expected = expected_errors(files, compiler=ctx.cut.name, pp_literals=True, standard=test.standard)
    warnings = expected_errors(files, 'warning', pp_literals=True, standard=test.standard)
    problems = verify_diagnostics(ctx, tr, expected, warnings, replace(r, stdout=''), test.path.parent)
    output = test.directives.get(f'PP-EXPECT[{ctx.cut.name}]', test.directives['PP-EXPECT'])
    want = pp_tokens.spellings('\n'.join(output), standard=test.standard)
    got = pp_tokens.spellings(r.stdout, preprocessed=True, standard=test.standard)
    if modules and ctx.cut.name == 'clang':
        # Clang spells its processed directive keywords with internal names in -E output.
        spelling = {'__preprocessed_module': 'module', '__preprocessed_import': 'import'}
        got = [spelling.get(token, token) for token in got]
    tr.check(f'-E output: {len(want)} token(s) expected, {len(got)} token(s) reported')
    if got != want:
        tr.note(diff_lines(want, got, 'expected', ctx.cut.name))
        problems.append('-E output differs from PP-EXPECT')
    if problems:
        raise (Crashed if crashed(r.status) else Failed)('; '.join(problems))


# --- run --------------------------------------------------------------------------------------

def expected_stdout(test):
    side = test.path.with_name(test.path.name + '.stdout')
    if side.is_file():
        return side.read_text()
    if 'STDOUT' in test.directives:
        return ''.join(l + '\n' for l in test.directives['STDOUT'])
    return None


def build_and_run(c, src, ctx, tr, flags, timeout, work, tag='', label='', env=None):
    """(compiled, exit status, stdout) of src built by c (in env, when given) and run."""
    exe = work / f'{c.name}{tag}.out'
    r = run(tr, f'{label}build', c.build(src, exe, flags), timeout, cwd=src.parent, env=env)
    if crashed(r.status):
        why = f'{c.name} crashed building {src.name} (exit {r.status})'
        raise Unresolved(why) if c.name in toolchain.ORACLES and c is not ctx.cut else Failed(why)
    if r.status != 0:
        return False, r.status, ''
    r = run(tr, f'{label}run', [*ctx.emulator, exe], timeout, cwd=work)
    return True, r.status, r.stdout


def peer_compiler(test, ctx):
    """The compiler of a test's PEER files: the oracle Clang, or Apple Clang with
    `PEER-WITH: apple-clang`, for `-fclass-call-abi=apple` (DECISIONS §1.6)."""
    who = test.one('PEER-WITH', 'clang').strip()
    if who == 'clang':
        clang = ctx.compilers['clang']
        need(clang, 'run')
        return 'clang', clang.exe
    if who == 'apple-clang':
        r = subprocess.run(['xcrun', '--find', 'clang++'], capture_output=True, text=True) if sys.platform == 'darwin' else None
        if r is None or r.returncode != 0 or not r.stdout.strip():
            raise Unresolved('PEER-WITH: apple-clang needs Apple Clang (xcrun clang++)')
        return 'apple-clang', r.stdout.strip()
    raise Unresolved(f'unknown PEER-WITH: {who}')


def peer_objects(test, ctx, tr, timeout, work):
    """The test's PEER files, each compiled by the peer compiler to an object linked with the
    test: a mixed-object ABI test (DECISIONS §5.4)."""
    objs = []
    for index, entry in enumerate(test.directives.get('PEER', [])):
        name = entry.strip()
        who, exe = peer_compiler(test, ctx)
        obj = Path(work) / f'peer-{index}.o'
        language = ['-x', 'c', '-std=c23'] if Path(name).suffix == '.c' else ['-std=c++26']
        flags = ctx.compilers['clang'].target_flags if who == 'clang' else []
        r = run(tr, f'{who} -c {name}', [exe, *language, *flags, '-fno-exceptions', '-c', name, '-o', str(obj)], timeout,
                cwd=test.path.parent)
        if r.status != 0:
            raise Unresolved(f'{who} could not compile the peer {name} (exit {r.status})')
        objs.append(str(obj))
    return objs


def run_run(test, ctx, tr, flags, timeout, work, named_results):
    need(ctx.cut, 'run')
    if 'CHECKS' in test.directives:
        flags = [*flags, '-DYCXX_TEST_REPORT_CHECKS=1']
    src, flags, failed = lower_proposals(test, ctx, tr, flags, timeout, work)
    if failed:
        raise Failed(f'ycxx rewrite failed (exit {failed.status})')
    flags = [*flags, *peer_objects(test, ctx, tr, timeout, work)]
    ok, st, out = build_and_run(ctx.cut, src, ctx, tr, flags, timeout, work)
    if not ok:
        raise Failed(f'did not compile (exit {st})')
    verify_run(test, tr, st, out, named_results, cut=ctx.cut.name, host=ctx.host)


def verify_run(test, tr, st, out, named_results=None, *, cut='ycxx', host=None):
    want = int(test.one('EXIT', '0'))
    stdout = expected_stdout(test)
    if test.named_checks():
        checks = test.named_checks(host or toolchain.HOST)
        xfails = check_xfails(test, cut, host)
        exit_check = test.one('EXIT-CHECK')
        missing = []
        if 'STDOUT-CHECKS' in test.directives:
            wanted = stdout.splitlines(keepends=True) if stdout is not None else []
            groups = test.check_groups()
            if len(wanted) != sum(count for _, count in groups):
                raise Unresolved('STDOUT-CHECKS line counts must cover the stdout expectation')
            actual = out.splitlines(keepends=True)
            start, results = 0, {}
            for name, count in groups:
                end = start + count
                if len(actual) >= end or st == want:
                    results[name] = 'PASS' if actual[start:end] == wanted[start:end] else 'FAIL'
                start = end
            for name, verdict in results.items():
                tr.note(f'YCXX-CHECK {name} {verdict}')
        else:
            results, ordinary = {}, []
            if exit_check:
                results[exit_check] = 'PASS' if st == want else 'FAIL'
                tr.note(f'YCXX-CHECK {exit_check} {results[exit_check]}')
            for line in out.splitlines(keepends=True):
                if not line.startswith('YCXX-CHECK '):
                    ordinary.append(line)
                    continue
                words = line.split()
                if (len(words) != 3 or words[1] not in checks or words[1] in results
                        or words[2] not in ('PASS', 'FAIL')):
                    raise Unresolved(f'invalid or repeated named check: {line.strip()}')
                results[words[1]] = words[2]
            missing = [check for check in checks if check not in results]
            out = ''.join(ordinary)
        for check in xfails:
            if check in results:
                results[check] = 'XFAIL' if results[check] == 'FAIL' else 'XPASS'
                tr.note(f'YCXX-CHECK {check} {results[check]}')
        if named_results is not None:
            named_results.update(results)
        if missing and (st == want or xfails):
            raise Unresolved('missing named checks: ' + ', '.join(missing))
        if failed := [check for check, verdict in results.items() if verdict == 'FAIL']:
            raise Failed('named checks failed: ' + ', '.join(failed))
        if unexpected := [check for check, verdict in results.items() if verdict == 'XPASS']:
            raise Failed('named checks unexpectedly passed: ' + ', '.join(unexpected))
        # A grouped program can return 1 to indicate a failed observation. Accept
        # that aggregate status only when every check ran with its expected result.
        if xfails and want == 0 and st == 1:
            st = 0
    tr.check(f'exit status {st}, expected {want}' + ('' if stdout is None else '; stdout compared'))
    if st != want:
        raise Failed(f'exit status {st}, expected {want}')
    if stdout is not None and out != stdout:
        tr.note(diff_lines(stdout.splitlines(), out.splitlines(), 'expected', 'actual'))
        raise Failed('stdout differs from the expected output')


# --- diff -------------------------------------------------------------------------------------

DIFF_FEATURE = {'run': 'run', 'verdict': 'syntax', 'preprocess': 'preprocess'}


def observe(c, mode, test, ctx, tr, flags, timeout, work):
    """What compiler c makes of the test, as a comparable value."""
    if mode == 'verdict':
        r = run(tr, f'{c.name} syntax', c.syntax(test.path, flags), timeout, cwd=test.path.parent)
        return ('crash', r.status) if crashed(r.status) else ('accept',) if r.status == 0 else ('reject',)
    if mode == 'preprocess':
        st, lines = preprocessed(c, test, ctx, tr, flags, timeout, work, False)
        return ('exit', st, tuple(lines) if st == 0 else ())
    ok, st, out = build_and_run(c, test.path, ctx, tr, flags, timeout, work, label=f'{c.name} ')
    return ('accept', st, out) if ok else ('reject',)


def show(v):
    if v[0] == 'crash':
        return f'crashed (exit {v[1]})'
    if v[0] == 'reject' or v == ('accept',):
        return v[0] + 'ed'
    if v[0] == 'exit':
        return f'-E exit {v[1]}, {len(v[2])} lines'
    return f'accepted, exit {v[1]}, stdout {v[2]!r:.80}'


def run_diff(test, ctx, tr, flags, timeout, work):
    mode = test.one('DIFF', 'run')
    if mode not in DIFF_FEATURE:
        raise Unresolved(f'unknown DIFF mode "{mode}" (run, verdict, preprocess)')
    need(ctx.cut, DIFF_FEATURE[mode])
    for o in toolchain.ORACLES:
        need(ctx.compilers[o], DIFF_FEATURE[mode])
    seen = {}
    for name in dict.fromkeys([ctx.cut.name, *toolchain.ORACLES]):
        tr.note(f'# {name}')
        seen[name] = observe(ctx.compilers[name], mode, test, ctx, tr, flags, timeout, work)
    for name, v in seen.items():
        tr.check(f'{name}: {show(v)}')
    if seen['clang'] != seen['gcc']:
        raise Unresolved(f'the oracles disagree: clang {show(seen["clang"])}; gcc {show(seen["gcc"])}')
    if seen[ctx.cut.name] != seen['clang']:
        raise Failed(f'{ctx.cut.name} {show(seen[ctx.cut.name])}; the oracles {show(seen["clang"])}')


# --- one test ---------------------------------------------------------------------------------

def compiler_matches(spec, cut, host):
    for item in spec.split(','):
        name, _, only = item.partition('@')
        if name in ('*', cut) and (not only or only == host):
            return True
    return False


def check_xfails(test, cut, host=None):
    host = host or toolchain.HOST
    checks = test.named_checks()
    active = set(test.named_checks(host))
    xfails = {}
    for value in test.directives.get('CHECK-XFAIL', ()):
        parts = value.split(maxsplit=2)
        if (len(parts) != 3 or 'CHECKS' not in test.directives or parts[0] not in checks
                or parts[0] == test.one('EXIT-CHECK')
                or not re.search(r'#\d+\b', parts[2])):
            raise Unresolved('CHECK-XFAIL needs a CHECKS name, compiler selector and issue')
        check, compiler, reason = parts
        for selector in compiler.split(','):
            name, at, only = selector.partition('@')
            if name not in ('*', 'ycxx', *toolchain.ORACLES) or at and only not in toolchain.TARGETS.values():
                raise Unresolved(f'unknown CHECK-XFAIL compiler selector {selector}')
        if check in active and compiler_matches(compiler, cut, host):
            if check in xfails:
                raise Unresolved(f'repeated CHECK-XFAIL for {check}')
            xfails[check] = reason
    return xfails


def xfail_reason(test, cut, host=None):
    """The reason test is expected to fail with compiler cut: `XFAIL: gcc,clang <why>`, `*` for any
    compiler, and `gcc@darwin-arm64` to expect it only on that host (toolchain.HOST's names)."""
    host = host or toolchain.HOST
    for v in test.directives.get('XFAIL', []):
        who, _, why = v.partition(' ')
        if compiler_matches(who, cut, host):
            return why.strip() or '(no reason given)'
    return None


def check_requirements(test, host, lacks):
    for req in ' '.join(test.directives.get('REQUIRES', [])).replace(',', ' ').split():
        if req in toolchain.FEATURES:
            if why := lacks(req):
                raise Unsupported(why)
        elif req in ('darwin', 'linux'):
            if req != host.split('-', 1)[0]:
                raise Unsupported(f'requires {req}')
        elif req == 'wasm':
            if not host.startswith('wasm'):
                raise Unsupported('requires wasm')
        elif req == 'wasi':
            if not host.endswith('-wasip1'):
                raise Unsupported('requires wasi')
        elif req in toolchain.TARGETS.values():
            if req != host:
                raise Unsupported(f'requires {req}')
        else:
            raise Unresolved(f'unknown REQUIRES "{req}"')


C23_FLAG_OPERANDS = {
    '-I', '-isystem', '-iquote', '-idirafter', '-include', '-imacros',
    '-D', '-U', '-F', '-iframework', '-L',
}
C23_JOINED_FLAG_OPERANDS = ('-I', '-D', '-U', '-F', '-L')
C23_FLAG_SWITCHES = {
    '-W', '-w', '-pedantic', '-pedantic-errors', '-nostdinc',
    '-ffreestanding', '-fhosted', '-fno-builtin', '-fsigned-char', '-funsigned-char',
    '-fcompat=spec', '-fcompat=gcc', '-fcompat=clang',
    '-lm', '-latomic', '-pthread',
}
C23_SUBJECT_OPTION = re.compile(
    r'-O(?:[0-3gsz]|fast)?|-g[0-3]?|-W[a-z][a-z0-9_-]+(?:=[a-zA-Z0-9_+-]+)?'
)


def check_c23_fixture_flags(flags):
    args = iter(flags)
    for flag in args:
        if (flag in ('-ansi', '-std', '--std') or
                flag.startswith(('-std=', '--std=', '-x', '--language', '@', '-fproposal='))):
            raise Unresolved(f'C23 fixture FLAGS must preserve the test dialect ({flag})')
        if flag in C23_FLAG_OPERANDS:
            operand = next(args, None)
            if operand is None or operand.startswith(('-', '@')):
                raise Unresolved(f'C23 fixture FLAGS require an operand after {flag}')
        elif not flag.startswith('-') or flag == '-':
            raise Unresolved(f'C23 fixture FLAGS cannot add a compiler input ({flag})')
        elif (flag not in C23_FLAG_SWITCHES and not flag.startswith(C23_JOINED_FLAG_OPERANDS)
                and not C23_SUBJECT_OPTION.fullmatch(flag)):
            raise Unresolved(f'C23 fixture FLAGS do not admit compiler option ({flag})')


def execute(test, ctx, *, named_results=None, report_details=None):
    tr = Transcript(ctx.cut.exe if ctx.cut.name == 'ycxx' else None)
    work = ctx.work / test.id
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    flags = ' '.join(test.directives.get('FLAGS', [])).split()
    if test.standard != 'c23' and ctx.cut.name != 'ycxx':
        flags = [f for f in flags if f != f'-fcompat={ctx.cut.name}']
    timeout = int(test.one('TIMEOUT', ctx.timeout))
    tr.note(f'# {test.kind} test {test.id} with {ctx.cut.name} ({ctx.cut.standard})')
    try:
        if checks := test.named_checks(ctx.host):
            if named_results is not None:
                named_results.update(dict.fromkeys(checks, 'NOTRUN'))
        if 'CHECK-XFAIL' in test.directives:
            check_xfails(test, ctx.cut.name, ctx.host)
        if test.standard == 'c23':
            check_c23_fixture_flags(flags)
            try:
                c23_peers(test.path, test.kind, test.directives)
            except (OSError, ValueError) as error:
                raise Unresolved(str(error)) from error
            if unsupported := sorted(CXX_ONLY_DIRECTIVES & test.directives.keys()):
                raise Unresolved(f'C23 fixtures do not support {", ".join(unsupported)}')
            if 'DRAFT-UNIT' in test.directives and test.kind != 'run':
                raise Unresolved('C23 DRAFT-UNIT needs a .run.c test')
            if ctx.cut.name == 'ycxx' and ctx.c23_compat:
                requested = f'-fcompat={ctx.c23_compat}'
                selectors = [f for f in flags if f.startswith('-fcompat=')]
                if len(selectors) > 1:
                    raise Unresolved('multiple C23 compatibility selectors')
                if selectors and selectors[0] != requested:
                    raise Unsupported(f'fixture requires {selectors[0]}, selected {requested}')
                if not selectors:
                    flags.append(requested)
        if 'DRAFT-PART' in test.directives and test.kind not in ('accept', 'reject', 'preprocess'):
            raise Unresolved('DRAFT-PART needs an accept, reject or preprocess test')
        if 'DRAFT-DIAGNOSTICS' in test.directives and ('DRAFT-UNIT' not in test.directives or test.kind != 'reject'):
            raise Unresolved('DRAFT-DIAGNOSTICS needs an ordered reject test')
        if 'DRAFT-PP-IMPORTS' in test.directives and ('DRAFT-UNIT' not in test.directives or test.kind != 'preprocess'):
            raise Unresolved('DRAFT-PP-IMPORTS needs an ordered preprocessing test')
        if test.kind != 'preprocess' and (has_pp_expectations(test.directives) or 'PP-MODULES' in test.directives):
            raise Unresolved(f'PP-EXPECT and PP-MODULES need a .pp{test.path.suffix} test')
        check_requirements(test, ctx.host, ctx.cut.lacks)
        if 'DRAFT-UNIT' in test.directives:
            if test.kind not in ('accept', 'reject', 'run', 'preprocess') or any(
                    key in test.directives for key in ('DRAFT-PART', 'PEER', 'PEER-WITH')):
                raise Unresolved('DRAFT-UNIT needs an accept, reject, run or preprocessing test without DRAFT-PART or PEER')
            if test.kind == 'preprocess':
                run_preprocess(test, ctx, tr, flags, timeout, work)
            else:
                run_draft_units(test, ctx, tr, flags, timeout, work)
        elif test.kind in ('accept', 'reject'):
            run_verify(test, ctx, tr, flags, timeout, work)
        elif test.kind == 'preprocess':
            run_preprocess(test, ctx, tr, flags, timeout, work)
        elif test.kind == 'run':
            run_run(test, ctx, tr, flags, timeout, work, named_results)
        elif test.kind == 'diff':
            run_diff(test, ctx, tr, flags, timeout, work)
        elif test.kind == 'incremental':
            incremental.run_test(test, ctx, tr, flags, timeout, work)
        code = 'PASS'
    except Unsupported as e:
        code = 'UNSUPPORTED'
        tr.note(f'unsupported: {e}')
    except Unresolved as e:
        code = 'UNRESOLVED'
        tr.note(f'UNRESOLVED: {e}')
    except Crashed as e:
        code = 'CRASH'  # becomes FAIL below, never XFAIL
        tr.note(f'FAIL: {e}')
    except Failed as e:
        code = 'FAIL'
        tr.note(f'FAIL: {e}')
    except TimedOut as e:
        code = 'TIMEOUT'
        tr.note(f'TIMEOUT: {e}')
    except (OSError, ValueError) as e:
        code = 'UNRESOLVED'
        tr.note(f'UNRESOLVED: {type(e).__name__}: {e}')
    if code == 'CRASH':
        code = 'FAIL'
    elif code in ('PASS', 'FAIL'):
        why = xfail_reason(test, ctx.cut.name, ctx.host)
        expected = ''
        if not why:
            why, _, expected = ctx.cut.xfail.get(test.id, '').partition(toolchain.XFAIL_DIAGNOSTIC)
        if code == 'FAIL' and expected and tr.first_error != expected:
            found = repr(tr.first_error) if tr.first_error is not None else 'no compiler error'
            tr.note(f'FAIL: failed for another reason: expected first error {expected!r}, found {found}')
        elif why:
            code = 'XFAIL' if code == 'FAIL' else 'XPASS'
            tr.note(f'{"expected to fail" if code == "XFAIL" else "XPASS: passed but marked XFAIL"}: {why}')
    if report_details is not None and ctx.c23_compat and test.standard == 'c23':
        report_details['c23_invocations'] = tr.c23_invocations
    if report_details is not None and tr.first_error is not None:
        report_details['first_error'] = tr.first_error
    if named_results:
        for check, verdict in named_results.items():
            if verdict == 'NOTRUN':
                tr.note(f'YCXX-CHECK {check} NOTRUN')
    return code, tr.output(), tr.steps
