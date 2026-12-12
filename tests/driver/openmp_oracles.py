"""Run published OpenMP cases through the project compiler and its black-box oracles."""

from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, replace
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import tempfile

from .transcript import Transcript


ARB_PIN = 'c9c948358f345ec9597879b86345f1085ec7fba5'  # OpenMP/Examples v6.1
ARB_DIGEST = '1323bd1cf021fe2570ac7a3e6a577534353dbe24d1788dc8e84711052c9460fc'
VV_PIN = '5997507973e2963cf38d1b2a9685e1cb52a08502'
VV_DIGEST = 'a4ef8569b66c891881ab350a0f26aff74958f9b11a4e017f4ee3e7e8992086e6'
VV_HOST_PROBE = re.compile(r'\bOMPVV_TEST_OFFLOADING\b')
VV_DEVICE_PROBE = re.compile(r'\bOMPVV_(?:TEST_OFFLOADING_PROBE|TEST_AND_SET_OFFLOADING|'
                             r'(?:TEST|TEST_AND_SET)_SHARED_ENVIRONMENT)\b')
VV_LINKED_DEVICE_DRIVER = Path('tests/4.5/application_kernels/qmcpack_target_static_lib.c')
VV_ENVIRONMENT = re.compile(r'test_(omp_[a-z0-9_]+)_env_(.+)')
VV_SKIP_STATUS = (-667) % 256  # OMPVV_SKIPPED_EXIT_CODE as a POSIX process status.
# Both reference runtimes can schedule every deferrable task on the same thread (#3004).
VV_TASKLOOP_IF = Path('tests/4.5/taskloop/test_taskloop_if.c')
VV_TASKLOOP_IF_DIGEST = 'efda519538e0c1016e0f0219dfc5e3c88c06656249fbc60ca4f0dfe6ff08b79d'
# Deferred transparent parents without dependences leave these two asserted orders unspecified (#3379).
VV_TRANSPARENT_IMPEX = Path('tests/6.0/task/test_task_transparent_impex.c')
VV_TRANSPARENT_IMPEX_DIGEST = 'ccca134bd8e8830782a76d863503e3556118aff12a428823dcae630b4120d8e0'
VV_TRANSPARENT_EXPORT = Path('tests/6.0/task/test_task_transparent_export.c')
VV_TRANSPARENT_EXPORT_DIGEST = '0fbbc853904eb2c56760413a7fda3c3b959b8a6912acaee326545189bbb3fb38'
VV_SCHEDULER_DEPENDENT = {
    (VV_TASKLOOP_IF, VV_TASKLOOP_IF_DIGEST),
    (VV_TRANSPARENT_IMPEX, VV_TRANSPARENT_IMPEX_DIGEST),
    (VV_TRANSPARENT_EXPORT, VV_TRANSPARENT_EXPORT_DIGEST),
}
# These examples document their expected output in the source comments.
ARB_TRANSPARENT_TASK = Path('tasking/sources/task_dep.14.c')
ARB_TRANSPARENT_TASK_DIGEST = '05efe9777f611d64536d80bfa25ae1d60442e5c06bb51cd78d879e22470f3294'
ARB_DISPATCH = Path('program_control/sources/dispatch.1.c')
ARB_DISPATCH_DIGEST = 'cb5d1746c431631c4144704a41a4f2a3d78f9ae779a48d58cc6f46d32cb1c0e3'
ARB_RECORD_REDUCTION = Path('data_environment/sources/udr.5.cpp')
ARB_RECORD_REDUCTION_DIGEST = '79a33272510549374b025394c4345790867dd531b6671e6c894ce50acf62bad6'
ARB_STDOUT = {
    (ARB_TRANSPARENT_TASK, ARB_TRANSPARENT_TASK_DIGEST): 'x = 1, y = 100\n',
    (ARB_DISPATCH, ARB_DISPATCH_DIGEST): 'in foo_variant1\nin foo\nin foo\nin foo_variant2\n'
                                        'in foo\nin foo_variant1\nin foo\n',
}
ARB_REQUIRED_DIRECTIVE = {(ARB_RECORD_REDUCTION, ARB_RECORD_REDUCTION_DIGEST): 'declare_reduction'}
COMPLETED = {'pass', 'scheduler-dependent'}
TAG = re.compile(r'@@(name|type|operation|expect|version|env)\s*:\s*(.+)')
DEVICE_PRAGMA = re.compile(r'^\s*#\s*pragma\s+omp\b[^\n]*\btarget\b|'
                           r'\[\[omp::[^\n]*\btarget\b|_Pragma\s*\("omp[^"\n]*\btarget\b', re.M)
DEVICE_ROUTINE = re.compile(r'\bomp_(?:target_\w+|is_initial_device|get_num_devices)\s*\(')
VERSION_GUARD = re.compile(r'^\s*#\s*(?:if\w*|elif\w*)\b[^\n]*\b_OPENMP\b', re.M)
OPERATIONS = {'compile', 'link', 'run'}
EXPECTATIONS = {'success', 'ct-error', 'rt-error', 'unspecified'}
OPENMP_FLAGS = {'ycxx': ('-fopenmp=experimental',), 'gcc': ('-fopenmp',),
                'clang': ('-fopenmp', '-fopenmp-version=61')}


@dataclass(frozen=True)
class Example:
    path: Path
    sha256: str
    language: str
    operation: str
    expected: str
    version: str
    env: tuple
    version_guard: bool
    deferred: str = ''
    scheduler_dependent: bool = False
    expected_stdout: str | None = None
    required_directive: str | None = None


def checked_sources(root, paths, pin, expected):
    digest = hashlib.sha256()
    sources = []
    for path in sorted(paths):
        if not path.is_file():
            continue
        source = path.read_bytes()
        relative = path.relative_to(root)
        content = hashlib.sha256(source)
        digest.update(relative.as_posix().encode() + b'\0' + content.digest())
        if path.suffix in {'.c', '.cpp', '.cc', '.cxx'}:
            sources.append((relative, content.hexdigest(), source.decode('utf-8', errors='replace')))
    if digest.hexdigest() != expected:
        raise ValueError(f'{root} does not match the pinned OpenMP source tree at {pin}')
    return sources


def device_source(text):
    return DEVICE_PRAGMA.search(text) or DEVICE_ROUTINE.search(text)


def arb_cases(root):
    sources = checked_sources(root, root.glob('*/sources/*'), ARB_PIN, ARB_DIGEST)
    cases = []
    for relative, digest, text in sources:
        tags = {}
        for key, value in TAG.findall(text):
            tags.setdefault(key, []).append(value.strip())
        if 'name' not in tags:
            continue  # An auxiliary source gets compiled through its owning example.
        language = tags['type'][0]
        operation = tags['operation'][0]
        expected = tags['expect'][0]
        effective = text.replace('\\\n', '')
        deferred = ''
        if operation == 'view':
            deferred = 'view-only'
        elif relative.parts[0] == 'devices' or device_source(effective):
            deferred = 'device-lane'
        elif operation not in OPERATIONS or expected not in EXPECTATIONS:
            deferred = 'unhandled-upstream-metadata'
        cases.append(Example(relative, digest, language, operation, expected,
                             tags['version'][0], tuple(tags.get('env', ())), bool(VERSION_GUARD.search(effective)),
                             deferred, expected_stdout=ARB_STDOUT.get((relative, digest)),
                             required_directive=ARB_REQUIRED_DIRECTIVE.get((relative, digest))))
    return cases


def vv_cases(root, include_host_probes=False):
    files = [*(root / 'tests').rglob('*'), *(root / 'ompvv').rglob('*')]
    sources = checked_sources(root, files, VV_PIN, VV_DIGEST)
    cases = []
    for relative, digest, text in sources:
        if relative.parts[0] != 'tests':
            continue
        effective = text.replace('\\\n', '')
        lane = ''
        if (relative == VV_LINKED_DEVICE_DRIVER or device_source(effective) or VV_DEVICE_PROBE.search(effective) or
                re.search(r'\b(?:target|offload|device)', relative.parts[2])):
            lane = 'device-lane'
        elif not re.search(r'\b(?:int|void)\s+main\s*\(', text):
            lane = 'auxiliary-source'
        elif not include_host_probes and VV_HOST_PROBE.search(effective):
            lane = 'host-with-offload-probe'
        # VV's Makefile passes test_<omp_variable>_env_<value> to its launcher as --env.
        setting = VV_ENVIRONMENT.fullmatch(relative.stem)
        env = (f'{setting[1].upper()}={shlex.quote(setting[2])}',) if setting else ()
        identity = (relative, digest)
        scheduler_dependent = identity in VV_SCHEDULER_DEPENDENT
        if identity == (VV_TASKLOOP_IF, VV_TASKLOOP_IF_DIGEST):
            # The case explicitly requests 1,000 threads. Bound the host team for the repeated runs.
            env += ('OMP_THREAD_LIMIT=8', 'OMP_DYNAMIC=FALSE')
        cases.append(Example(relative, digest, 'C' if relative.suffix == '.c' else 'C++',
                             'run', 'success', relative.parts[1], env, bool(VERSION_GUARD.search(effective)),
                             lane, scheduler_dependent))
    return cases


def environment(example, thread_limit=None):
    env = {name: value for name, value in os.environ.items() if not name.startswith(('OMP_', 'KMP_', 'GOMP_'))}
    env.update(LC_ALL='C', OMP_NUM_THREADS='4', OMP_TARGET_OFFLOAD='disabled')
    for line in example.env:
        for setting in shlex.split(line):
            name, separator, value = setting.partition('=')
            if not separator or not re.fullmatch(r'OMP_[A-Z0-9_]+', name):
                raise ValueError(f'{example.path}: invalid OpenMP environment setting {setting!r}')
            env[name] = value
    if thread_limit is not None:
        case_limit = env.get('OMP_THREAD_LIMIT', '')
        if case_limit.isdecimal() and int(case_limit) > 0:
            thread_limit = min(thread_limit, int(case_limit))
        env['OMP_THREAD_LIMIT'] = str(thread_limit)
    return env


def verdict(status, expected, stage):
    if status is None:
        return 'timeout'
    if status < 0 or (stage != 'run' and status not in (0, 1)):
        return 'process-error'
    if expected == 'ct-error':
        return 'rejected' if status == 1 else 'unexpected-accept'
    if expected in {'rt-error', 'unspecified'}:
        return 'observed' if status == 0 else f'observed-{stage}-nonzero'
    return 'pass' if status == 0 else f'{stage}-fail'


def replay_stdout(transcript, command, expected, cwd, env, timeout, caps):
    transcript.check(f'expected stdout {expected!r}')
    checks = {}
    for threads in caps:
        settings = dict(env, OMP_NUM_THREADS=str(threads), OMP_THREAD_LIMIT=str(threads), OMP_DYNAMIC='FALSE')
        check = {'matches': 0, 'exit_statuses': []}
        checks[threads] = check
        for attempt in range(1, 21):
            result = transcript.run(f'run cap {threads} attempt {attempt}', command, cwd=cwd, env=settings,
                                    timeout=timeout)
            check['exit_statuses'].append(result.status)
            if result.status != 0:
                return result, checks
            matched = result.stdout == expected
            check['matches'] += matched
            if not matched:
                transcript.check(f'stdout mismatch at cap {threads}, attempt {attempt}')
    return result, checks


def run_example(example, root, compiler, timeout, report, additional_flags, skip_status, thread_limit=None):
    if example.deferred:
        return {'verdict': example.deferred}
    if not compiler.available:
        return {'verdict': 'compiler-unavailable', 'reason': compiler.why_missing}
    transcript = Transcript()
    env = environment(example, thread_limit)
    transcript.check(f'{example.language} source compiled as C++, expected {example.operation}/{example.expected}')
    transcript.check(' '.join(f'{name}={value!r}' for name, value in sorted(env.items()) if name.startswith('OMP_')))
    transcript_path = report / compiler.name / example.path.with_suffix(example.path.suffix + '.log')
    transcript_path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='openmp-arb-', dir=report) as staging:
        work = Path(staging)
        original = root / example.path
        source = original
        if original.suffix == '.c':
            source = work / original.with_suffix('.cpp').name
            source.write_bytes(original.read_bytes())
        obj, program = work / 'example.o', work / 'example'
        flags = OPENMP_FLAGS[compiler.name]
        warning_flags = ('-Wunknown-pragmas',) if example.required_directive and compiler.name == 'gcc' else ()
        compile_flags = [*flags, *additional_flags, *warning_flags, '-I', original.parent, '-c']
        commands = [('compile', compiler.build(source, obj, compile_flags))]
        if example.operation != 'compile' and example.expected != 'ct-error':
            commands.append(('link', compiler.build(obj, program, flags)))
        # An unspecified outcome records build evidence without executing that behavior.
        if example.operation == 'run' and example.expected not in {'ct-error', 'unspecified'}:
            commands.append(('run', [program]))
        steps = {}
        run_statuses = []
        stdout_checks = None
        for stage, command in commands:
            if stage == 'run' and example.expected_stdout is not None:
                caps = (int(env['OMP_THREAD_LIMIT']),) if thread_limit is not None else (1, 2, 8)
                result, stdout_checks = replay_stdout(transcript, command, example.expected_stdout, work, env, timeout,
                                                      caps)
                steps[stage] = result.status
                break
            if stage == 'run' and example.scheduler_dependent:
                for attempt in range(1, 6):
                    result = transcript.run(f'run {attempt}', command, cwd=work, env=env, timeout=timeout)
                    run_statuses.append(result.status)
                    if result.status not in (0, 1):
                        break
                steps[stage] = result.status
                break
            result = transcript.run(stage, command, cwd=work, env=env, timeout=timeout)
            steps[stage] = result.status
            if result.status != 0:
                break
        status = verdict(result.status, example.expected, stage)
        if run_statuses and result.status in (0, 1):
            status = 'scheduler-dependent'
        elif stage == 'run' and result.status is not None and result.status == skip_status:
            status = 'suite-skip'
        elif run_statuses and result.status not in (0, 1) and result.status is not None:
            status = 'process-error'
        if status == 'pass' and stdout_checks is not None and any(
                cap['matches'] != len(cap['exit_statuses']) for cap in stdout_checks.values()):
            status = 'output-mismatch'
        if status == 'pass' and warning_flags and stage == 'compile':
            directive = re.escape(example.required_directive)
            if re.search(rf'#\s*pragma\s+omp\s+{directive}\b[^\n]*\[-Wunknown-pragmas\]', result.stderr):
                transcript.check(f'compiler ignored required OpenMP directive {example.required_directive}')
                status = 'directive-ignored'
        if status == 'pass' and example.version_guard and compiler.name == 'ycxx':
            status = 'conditional-pass'
    transcript_path.write_text(transcript.output(), encoding='utf-8')
    record = {'verdict': status, 'exit_status': steps, 'transcript': str(transcript_path.relative_to(report))}
    if status == 'directive-ignored':
        record['ignored_directive'] = example.required_directive
    if run_statuses:
        record['run_exit_statuses'] = run_statuses
    if stdout_checks is not None:
        record['stdout_checks'] = stdout_checks
    return record


def check_reference_compilers(compilers, report, timeout, required):
    # Verify flags, headers, the linker and the runtime before using a compiler as an oracle.
    source = 'int main() { omp_set_num_threads(1); return omp_get_max_threads() != 1; }\n'
    with tempfile.TemporaryDirectory(prefix='openmp-oracle-', dir=report) as directory:
        work = Path(directory)
        case = Example(Path('probe.cpp'), '', 'C++', 'run', 'success', '', (), False)
        (work / case.path).write_text('#include <omp.h>\n' + source, encoding='utf-8')
        for name in ('gcc', 'clang'):
            compiler = compilers[name]
            if not compiler.available:
                continue
            result = run_example(case, work, compiler, timeout, report, (), None)
            if result['verdict'] == 'pass':
                continue
            reason = f'OpenMP toolchain probe failed (see {report / result["transcript"]})'
            if required:
                raise ValueError(f'{name}: {reason}')
            compilers[name] = replace(compiler, exe=None, why_missing=reason)


def select_cases(cases, paths):
    if not paths:
        return cases
    requested = set(paths)
    unknown = requested - {case.path.as_posix() for case in cases}
    if unknown:
        raise ValueError('unknown OpenMP case paths: ' + ', '.join(sorted(unknown)))
    return [case for case in cases if case.path.as_posix() in requested]


def baseline_passes(path, suite, pin, cases, selected=None, compatibility='spec', host_probes=False,
                    thread_limit=None):
    if path is None:
        return set()
    data = json.loads(path.read_text(encoding='utf-8'))
    if not isinstance(data, dict) or data.get('suite') != suite or data.get('upstream_pin') != pin:
        raise ValueError(f'{path} is from a different OpenMP oracle suite or revision')
    if data.get('ycxx_compatibility', 'spec') != compatibility:
        raise ValueError(f'{path} is from a different ycxx compatibility mode')
    if data.get('vv_host_probes', False) != host_probes:
        raise ValueError(f'{path} has a different OpenMP VV host-probe setting')
    if data.get('openmp_thread_limit') != thread_limit:
        raise ValueError(f'{path} has a different OpenMP thread limit')
    try:
        digests = {row['path']: row['sha256'] for row in data['examples']}
        passed = {row['path'] for row in data['examples'] if row['compilers']['ycxx']['verdict'] in COMPLETED}
    except (KeyError, TypeError) as e:
        raise ValueError(f'{path} is missing OpenMP example results') from e
    all_digests = {case.path.as_posix(): case.sha256 for case in cases}
    selected_digests = all_digests if selected is None else {case.path.as_posix(): case.sha256 for case in selected}
    if digests != all_digests and digests != selected_digests:
        raise ValueError(f'{path} has different OpenMP example sources')
    return passed & selected_digests.keys()


def run(root, repo, compilers, ui, jobs, timeout, list_only, suite, require_oracles, baseline, paths, compatibility,
        host_probes, thread_limit=None):
    root = root.resolve()
    cases = vv_cases(root, host_probes) if suite == 'vv' else arb_cases(root)
    pin = VV_PIN if suite == 'vv' else ARB_PIN
    flags = ('-I', root / 'ompvv') if suite == 'vv' else ()
    skip_status = VV_SKIP_STATUS if suite == 'vv' else None
    selected = select_cases(cases, paths)
    previous_passes = baseline_passes(baseline, suite, pin, cases, selected, compatibility, host_probes, thread_limit)
    cases = selected
    if list_only:
        for case in cases:
            ui.line(f'{case.path}\t{case.language}\t{case.operation}\t{case.expected}\t{case.deferred}')
        return False
    mode = 'cold' if os.environ.get('YCXX_NO_DAEMON') else 'resident'
    logs = repo / 'build' / 'test-logs'
    logs.mkdir(parents=True, exist_ok=True)
    report = Path(tempfile.mkdtemp(prefix=f'openmp-{suite}-{mode}-', dir=logs))
    check_reference_compilers(compilers, report, timeout, require_oracles)
    for compiler in compilers.values():
        ui.info(compiler.name, compiler.version if compiler.available else compiler.why_missing)
    cap_label = f', worker cap {thread_limit}' if thread_limit is not None else ''
    ui.info(f'OpenMP {suite.upper()}', f'{len(cases)} files, ycxx {mode}, -fcompat={compatibility}{cap_label}')

    ycxx_flags = (*flags, f'-fcompat={compatibility}')

    def probe(case):
        return {name: run_example(case, root, compiler, timeout, report,
                                  ycxx_flags if name == 'ycxx' else flags, skip_status, thread_limit)
                for name, compiler in compilers.items()}

    rows = []
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for index, (case, results) in enumerate(zip(cases, pool.map(probe, cases)), 1):
            row = {'path': case.path.as_posix(), 'sha256': case.sha256, 'language': case.language,
                   'operation': case.operation, 'expected': case.expected, 'version': case.version,
                   'environment': case.env, 'openmp_version_guard': case.version_guard, 'compilers': results}
            if case.expected_stdout is not None:
                row['expected_stdout'] = case.expected_stdout
            rows.append(row)
            ui.status(f'  {index}/{len(cases)} {case.path}')
    regressed = sorted(row['path'] for row in rows
                       if row['path'] in previous_passes and row['compilers']['ycxx']['verdict'] not in COMPLETED)
    reference_passes = Counter()
    for row in rows:
        if row['expected'] != 'success':
            continue
        passed = tuple(name for name in ('clang', 'gcc') if row['compilers'][name]['verdict'] == 'pass')
        if passed:
            reference_passes[' and '.join(passed)] += 1
    data = {'suite': suite, 'upstream_pin': pin, 'ycxx_mode': mode, 'ycxx_compatibility': compatibility,
            'vv_host_probes': host_probes, 'openmp_thread_limit': thread_limit,
            'regressions': regressed,
            'positive_reference_passes': dict(reference_passes),
            'compilers': {name: compiler.version for name, compiler in compilers.items()}, 'examples': rows}
    (report / 'report.json').write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8')
    with (report / 'report.tsv').open('w', encoding='utf-8') as table:
        table.write('\t'.join(['example', 'language', 'operation', 'expectation', *compilers]) + '\n')
        for row in rows:
            columns = [row[key] for key in ('path', 'language', 'operation', 'expected')]
            columns.extend(row['compilers'][name]['verdict'] for name in compilers)
            table.write('\t'.join(columns) + '\n')
    for name in compilers:
        totals = Counter(row['compilers'][name]['verdict'] for row in rows)
        ui.info(name, ', '.join(f'{count} {outcome}' for outcome, count in sorted(totals.items())))
    ui.info('positive reference passes', f'{reference_passes.total()} on either compiler, '
            f'{reference_passes["clang and gcc"]} on both, {reference_passes["clang"]} on Clang only, '
            f'{reference_passes["gcc"]} on GCC only')
    ui.info('report', str(report / 'report.tsv'))
    for path in regressed:
        ui.fail('OpenMP regression', path)
    return bool(regressed)
