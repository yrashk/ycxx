"""Exact-checkout C23 driver results from one main CI run (#3428)."""

from collections import Counter
import hashlib
import io
import json
import re
import selectors
import subprocess
import sys
import time
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tests.driver.discover import C23_ROOTS, c23_peers, directives_of, kind_of  # noqa: E402

from tests.driver.kinds import c23_ordered_inputs  # noqa: E402

REPO = 'yrashk/ycxx'
HOSTS = {
    'test-logs-linux-x86_64': 'linux-x86_64',
    'test-logs-linux-arm64': 'linux-arm64',
    'test-logs-macos-arm64-shard-1': 'darwin-arm64',
    'test-logs-macos-arm64-shard-2': 'darwin-arm64',
}
VERDICTS = {'PASS', 'FAIL', 'XFAIL', 'XPASS', 'TIMEOUT', 'UNRESOLVED', 'UNSUPPORTED'}
VERSION = re.compile(r'\(git ([0-9a-f]{9,40}), \d{4}-\d{2}-\d{2}\)\Z')
MAX_ARCHIVE = 8 << 20
MAX_REPORT = 32 << 20


def require(ok):
    if not ok:
        raise ValueError('inconsistent C23 evidence')


def inventory(repo):
    return _inventory(repo, C23_ROOTS, '*.c')


def control_inventory(repo):
    return _inventory(repo, (Path('own/c23'),), '*.cpp')


def _inventory(repo, roots, pattern):
    tests = (repo / 'tests').resolve()
    expected = {}
    for root in roots:
        for path in (tests / root).rglob(pattern):
            kind = kind_of(path)
            if not kind or not path.is_file() or path.is_symlink() or not path.resolve().is_relative_to(tests / root):
                continue
            # Derive the build steps from the checkout using the driver's sibling checks.
            directives = directives_of(path.read_text(encoding='utf-8', errors='replace'))
            if path.suffix == '.cpp':
                # Only standalone controls use the same sibling peer and build contract.
                require(kind != 'diff' and 'DRAFT-UNIT' not in directives)
            names = c23_peers(path, kind, directives)
            compiler = directives.get('PEER-WITH', ['clang'])[0]
            units = c23_ordered_inputs(path, directives)
            # Ordered runs have one expected process status. Match Test.one's last directive.
            expected_exit = int(directives.get('EXIT', ['0'])[-1]) if units else None
            if units:
                commands = tuple(f'compile {src.name}' for src, role in units if role is None) + ('link',)
            elif kind == 'run':
                commands = tuple(f'{compiler} -c {name}' for name in names) + ('build',)
            else:
                commands = ()
            expected[path.relative_to(tests).as_posix()] = (kind, commands, expected_exit)
    return expected


def verify_steps(host, name, kind, commands, expected_exit, code, steps):
    require(isinstance(steps, list) and all(isinstance(s, str) for s in steps))
    if code not in ('PASS', 'XPASS'):
        return
    if name.endswith('.cpp') and kind != 'run':
        command = f'ycxx -E {Path(name).name}' if kind == 'preprocess' else 'syntax'
        status = 1 if kind == 'reject' else 0
        require(len(steps) == 1 and re.fullmatch(re.escape(command) + rf' exit {status} [0-9]+\.[0-9]{{2}}s', steps[0]))
    elif kind == 'preprocess':
        require(any(s.startswith(f'ycxx -E {Path(name).name} exit 0 ') for s in steps))
    elif kind == 'run':
        require(len(steps) == len(commands) + 1)
        for command, step in zip(commands, steps):
            require(host.startswith('darwin-') or not command.startswith('apple-clang '))
            require(re.fullmatch(re.escape(command) + r' exit 0 [0-9]+\.[0-9]{2}s', step))
        result = re.fullmatch(r'run exit ([0-9]+) [0-9]+\.[0-9]+s', steps[-1])
        require(result and (expected_exit is None or int(result[1]) == expected_exit))
    else:
        status = 1 if kind == 'reject' else 0
        require(any(s.startswith(f'syntax exit {status} ') for s in steps))


def collect(expected, revision, reports):
    return _collect(expected, revision, reports, controls=False)


def collect_controls(expected, revision, reports):
    return _collect(expected, revision, reports, controls=True)


def _collect(expected, revision, reports, *, controls):
    """Reject partial or overlapping shards. Keep only checkout names and enumerated verdicts."""
    require(re.fullmatch('[0-9a-f]{40}', revision) and reports.keys() == HOSTS.keys() and expected)
    standard = 'c++26' if controls else 'c23'
    root, suffix = ('own', 'cpp') if controls else ('(?:own|wg14)', 'c')
    component = r'[a-zA-Z0-9_-][a-zA-Z0-9_.-]*'
    for name, (kind, _, _) in expected.items():
        require(re.fullmatch(rf'{root}/c23/(?:{component}/)*{component}\.{suffix}', name)
                and kind in ('accept', 'reject', 'run', 'preprocess') and kind_of(Path(name)) == kind)
    results = {host: {} for host in HOSTS.values()}
    for artifact, host in HOSTS.items():
        report = reports[artifact]
        meta = report['meta']
        require(meta.get('compiler under test') == 'ycxx' and meta.get('dirty') is False
                and meta.get('target host') == host and meta.get('revision') == revision)
        for key in ('ycxx', 'ycxx (c23)'):
            version = VERSION.search(meta.get(key, ''))
            require(version and revision.startswith(version[1]))
        rows = results[host]
        before = len(rows)
        for test in report['tests']:
            name = test.get('name')
            if not isinstance(name, str):
                require(not controls and test.get('standard') == 'c++26')
                continue
            # Route colocated controls by path before validating the reported
            # standard. A mislabeled control cannot invalidate the C evidence.
            control = name.startswith('own/c23/') and name.endswith('.cpp')
            if control != controls:
                continue
            if not controls and test.get('standard') != 'c23' and not name.endswith('.c'):
                continue
            require(name in expected and name not in rows and test.get('standard') == standard)
            kind, commands, expected_exit = expected[name]
            require(test.get('kind') == kind and test.get('code') in VERDICTS)
            verify_steps(host, name, kind, commands, expected_exit, test['code'], test.get('steps'))
            rows[name] = test['code']
        require(len(rows) > before)
    require(all(rows.keys() == expected.keys() for rows in results.values()))
    return results


def api(path, limit=2 << 20):
    """Bound download time and response size. Never print signed URLs or the downloaded content."""
    deadline = time.monotonic() + 45
    with subprocess.Popen(['gh', 'api', f'repos/{REPO}/actions/{path}'], stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, bufsize=0) as process, selectors.DefaultSelector() as poll:
        try:
            poll.register(process.stdout, selectors.EVENT_READ)
            data = bytearray()
            while poll.select(deadline - time.monotonic()):
                chunk = process.stdout.read(65536)
                if not chunk:
                    require(process.wait(timeout=5) == 0)
                    return data
                data.extend(chunk)
                require(len(data) <= limit and time.monotonic() < deadline)
            raise TimeoutError
        finally:
            if process.poll() is None:
                process.kill()


def download_archive(artifact, run):
    ref = artifact['workflow_run']
    require(type(artifact['size_in_bytes']) is int and ref['id'] == run['id'] and ref['head_sha'] == run['head_sha'] and ref['head_branch'] == 'main'
            and ref['head_repository_id'] == ref['repository_id'] == run['repository']['id']
            and artifact['expired'] is False and 0 < artifact['size_in_bytes'] <= MAX_ARCHIVE
            and type(artifact['id']) is int and artifact['id'] > 0)
    data = api(f'artifacts/{artifact["id"]}/zip', artifact['size_in_bytes'])
    require(len(data) == artifact['size_in_bytes'] and 'sha256:' + hashlib.sha256(data).hexdigest() == artifact['digest'])
    return data


def read_member(artifact, run, filename, limit):
    data = download_archive(artifact, run)
    # Read one member in memory. Never extract paths from the archive.
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        require(archive.namelist().count(filename) == 1)
        entry = archive.getinfo(filename)
        require(entry.orig_filename == filename and entry.file_size <= limit
                and entry.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED))
        # Bound the inflated bytes independently of the size declared by the ZIP.
        with archive.open(entry) as member:
            raw = member.read(limit + 1)
        require(len(raw) == entry.file_size)
        return raw


# Keep the publication inventory independent of the observations. Each fixture
# has four peer controls (eight for stack) and 48 mixed runs per host.
ABI_TARGETS = {'linux-x86_64': 'x86_64-pc-linux-gnu', 'linux-arm64': 'aarch64-unknown-linux-gnu',
               'darwin-arm64': 'arm64-apple-darwin'}
DARWIN_STACK_INPUTS = {
    'after8-c': '5ecf1e0e060b1a0d7e6c776073fb2d2ba86c77d7e7645fdde7613bf10a4bfbcb',
    'after8-cpp': 'f24aa4f3164157743473972fbbbd8c4fbb237ecb43921f22466173dd963e70e1',
    'after9-c': 'ed2da812c39e8cf34757dd9e965a1ee999013473721456b962e1ca190817caba',
    'after9-cpp': 'd0eb3c9f4816950911b87044dd7ba05aae952f548feb7a86854f8d78e7255c16',
}
ABI_SOURCES = {
    'short-enum': {'short_enum_exchange': ('provider.run.c',)},
    'stack': {f'after{n}-{lang}': (f'provider.{lang}', f'caller{n}.{other}', 'provider.h', f'caller{n}.h')
              for n in (8, 9) for lang, other in (('c', 'cpp'), ('cpp', 'c'))},
    'record': {
        'value_bit_fields': ('values.run.c', 'values.h'),
        'array_transport': ('transport.run.c', 'provider.h'),
        'pointer_transport': ('transport.run.c', 'provider.h'),
        'nested_transport': ('transport.run.c', 'provider.h'),
        'union_transport': ('transport.run.c', 'provider.h'),
        'union_bit_fields': ('union.run.c', 'access.h'),
        'record_factory_callback': ('factory.run.c', 'factory.h'),
        'record_call_init': ('read.run.c', 'read.h'),
        'record_call_assign': ('assign.run.c', 'assign.h'),
        'record_call_arg': ('dispatch.run.c', 'dispatch.h'),
        'record_call_return': ('forward.run.c', 'forward.h'),
        'bool_bit_fields': ('bool.run.c', 'access.h'),
    },
    'callback': {name: ('mixed.run.c', 'provider.h', 'checks.h')
                 for name in ('callback-storage', 'linked-callbacks', 'callback-parameter-bounds')} | {
        'wide-record-callbacks': ('dispatch.run.c', 'dispatch.h', 'caller.h', 'handlers.h'),
    },
}
ABI_ARTIFACTS = {f'c23-{suite}-abi-{host}': (suite, host) for suite in ABI_SOURCES for host in ABI_TARGETS}


def abi_cases(suite):
    for name in ABI_SOURCES[suite]:
        for peer in ('gcc', 'clang'):
            for opt in ('-O0', '-O2'):
                yield name, peer, opt, 'peer', peer, peer, '', 'peer'
                if suite == 'stack':
                    other = 'gcc' if peer == 'clang' else 'clang'
                    yield name, peer, opt, 'peer', peer, other, '', 'peer'
                for provider, consumer in ((peer, 'ycxx'), ('ycxx', peer)):
                    for profile in ('spec', 'gcc', 'clang'):
                        for mode in ('cold', 'resident'):
                            yield name, peer, opt, 'abi', provider, consumer, profile, mode


def check_abi_commands(row, sources, revision):
    commands, versions = row.get('commands'), row.get('versions')
    require(isinstance(commands, dict) and commands.keys() == {*sources, 'link', 'run'}
            and commands['run'] == ['./program'] and isinstance(versions, dict))
    darwin = row['target'] == 'arm64-apple-darwin'
    native = ['cxx', '--target=' + row['target'], '-nostdinc', '-fcompat=' + row['profile']]
    objects = []
    for source, role in zip(sources, ('provider', 'consumer')):
        compiler = row[role]
        command = commands[source]
        require(isinstance(command, list) and command and all(isinstance(v, str) for v in command))
        exe = Path(command[0]).name
        if compiler == 'ycxx':
            version = VERSION.search(versions.get('ycxx', ''))
            require(exe == 'ycxx' and version and revision.startswith(version[1]))
            flags = native
        else:
            cpp = source.endswith('.cpp')
            banner = versions.get('c++' if cpp else 'c', '')
            if compiler == 'gcc':
                require(exe in (('g++', 'g++-16') if cpp else ('gcc', 'gcc-16'))
                        and re.search(r'(gcc|g\+\+).*\b16\.2\.0\b', banner, re.I))
            else:
                require(exe in (('clang++', 'clang++-23') if cpp else ('clang', 'clang-23'))
                        and re.search(r'clang version 23\.1\.(5|8)\b' if darwin
                                      else r'clang version 23\.1\.(6|8|9)\b', banner))
            flags = [row['opt'], '-std=c++26' if cpp else '-std=c23', '-pedantic-errors', '-nostdinc', '-fno-lto']
            if compiler == 'clang' and not darwin:
                flags.append('-fno-addrsig')
        objects.append(Path(source).stem + '.o')
        require(command[1:] == [*flags, '-c', source, '-o', objects[-1]])
    # The consumer links the program using its own driver.
    ycxx = row['consumer'] == 'ycxx'
    flags = [] if darwin else ['-nostdlib' if ycxx else '-no-pie']
    require(commands['link'] == [commands[sources[1]][0], *(native if ycxx else []),
                                 *flags, *objects, '-o', 'program'])


def pinned_stack_pair(row, sources):
    # Determine the exception before checking the reported verdict.
    if row['target'] != 'arm64-apple-darwin' or {row['provider'], row['consumer']} not in (
            {'gcc', 'clang'}, {'gcc', 'ycxx'}):
        return False
    for source, role in zip(sources, ('provider', 'consumer')):
        compiler = row[role]
        if compiler == 'ycxx':
            continue
        cpp = source.endswith('.cpp')
        banner = row['versions']['c++' if cpp else 'c']
        if compiler == 'gcc':
            exe = 'g++-16' if cpp else 'gcc-16'
            if banner != f'{exe} (Homebrew GCC 16.2.0) 16.2.0':
                return False
        elif banner.split()[:3] != ['clang', 'version', '23.1.5']:
            return False
    require(hashlib.sha256(json.dumps(row['inputs'], sort_keys=True).encode()).hexdigest()
            == DARWIN_STACK_INPUTS[row['name']])
    return True


def stack_disagreement(row, sources):
    status = row['status']['run']
    fields = ('first.a[0]', 'between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end')
    if 0 <= status < 64:
        mismatches = [name for i, name in enumerate(fields) if status & (1 << i)]
    else:
        require(129 <= status <= (136 if row['name'].startswith('after8-') else 137))
        mismatches = [f'p{status - 128}']
    require(row.get('stack_mismatches') == mismatches and row['passed'] == (status == 0))
    pinned = pinned_stack_pair(row, sources)
    if row['passed']:
        require(not pinned and 'expected_stack_status' not in row)
        return False
    if row.get('error') == 'run failed':
        require((not pinned and 'expected_stack_status' not in row) or
                (pinned and status != 62 and row.get('expected_stack_status') == 62))
        return False
    require(pinned and row.get('error') == 'known Darwin GCC stack disagreement (#5033)'
            and status == 62 and type(row.get('expected_stack_status')) is int
            and row['expected_stack_status'] == status and not row.get('diagnostics'))
    return True


def collect_abi(revision, reports, repo=None):
    require(re.fullmatch('[a-f0-9]{40}', revision) and reports.keys() == ABI_ARTIFACTS.keys())
    result = {suite: {} for suite in ABI_SOURCES}
    inputs = {}
    compilers = {}
    for key, (suite, host) in ABI_ARTIFACTS.items():
        remaining = set(abi_cases(suite))
        rows = reports[key]
        require(isinstance(rows, list) and len(rows) == len(remaining))
        passed = known = 0
        totals, successes = Counter(), Counter()
        statuses, mismatches = Counter(), Counter()
        resident_pid = None
        images = {}
        for row in rows:
            require(isinstance(row, dict) and row.get('revision') == revision
                    and row.get('target') == ABI_TARGETS[host] and row.get('wide') is False
                    and type(row.get('passed')) is bool)
            cell = tuple(row.get(k) for k in ('name', 'peer', 'opt', 'kind', 'provider', 'consumer', 'profile', 'mode'))
            require(all(isinstance(field, str) for field in cell) and cell in remaining)
            remaining.remove(cell)
            totals[row['kind']] += 1
            if not row['passed'] and suite in ('callback', 'record'):
                continue
            name = row['name']
            source, *headers = ABI_SOURCES[suite][name]
            caller = headers.pop(0) if suite == 'stack' else 'observer.cpp'
            status = row.get('status')
            require(row.get('stage') == 'run' and isinstance(status, dict)
                    and status.keys() == {source, caller, 'link', 'run'}
                    and all(type(rc) is int and (rc == 0 or stage == 'run') for stage, rc in status.items())
                    and (not row['passed'] or ('error' not in row and status['run'] == 0)))
            files, objects = row.get('inputs'), row.get('objects')
            require(isinstance(files, dict) and files.keys() == {source, caller, 'api.h', *headers}
                    and isinstance(objects, dict) and objects.keys() == {Path(f).stem + '.o' for f in (source, caller)})
            require(isinstance(row.get('diagnostics'), dict) and 'run' not in row['diagnostics']
                    and ('pid' in row) == (row['mode'] == 'resident'))
            if row['passed']:
                require('command' not in row)
            else:
                require(row.get('command') == ['./program'] and status['run'] != 0)
                if suite == 'short-enum':
                    require(row.get('error') == 'run failed')
            check_abi_commands(row, (source, caller), revision)
            if suite == 'stack':
                known += stack_disagreement(row, (source, caller))
                statuses[str(status['run'])] += 1
                mismatches.update(row['stack_mismatches'])
            digests = [*files.values(), *objects.values(), row.get('sha256')]
            if row['kind'] == 'abi':
                compiler = row.get('compiler_sha256')
                digests.append(compiler)
                require(compilers.setdefault(host, compiler) == compiler)
                # The peer runner requires identical objects and executables
                # for each successful cold/resident pair, regardless of row order.
                image = objects, row.get('sha256')
                require(images.setdefault(cell[:-1], image) == image)
                if row['mode'] == 'resident':
                    require(type(row.get('pid')) is int and row['pid'] > 0)
                    resident_pid = resident_pid or row['pid']
                    require(row['pid'] == resident_pid)
            require(all(isinstance(d, str) and re.fullmatch('[a-f0-9]{64}', d) for d in digests))
            if name not in inputs and repo is not None:
                root = (repo / 'tests/daemon/c23_packed' if suite == 'stack'
                        else repo / 'tests/own/c23/expressions' / name)
                inputs[name] = {f: hashlib.sha256((root / f).read_bytes()).hexdigest() for f in files}
            require(inputs.setdefault(name, files) == files)
            successes[row['kind']] += row['passed']
            passed += row['passed']
        require(not remaining)
        result[suite][host] = dict(passed=passed, total=len(rows))
        for kind in ('peer', 'abi'):
            result[suite][host][kind] = dict(passed=successes[kind], total=totals[kind])
        if suite == 'stack':
            result[suite][host].update(known=known, unexpected=len(rows) - passed - known,
                                       statuses=dict(statuses), mismatches=dict(mismatches))
    return result


def native_abi(repo, revision, artifacts, run):
    from tests.driver.c23_gate import unique
    reports = {}
    for artifact in artifacts:
        key = artifact['name']
        if key not in ABI_ARTIFACTS:
            continue
        require(key not in reports)
        suite, _ = ABI_ARTIFACTS[key]
        raw = read_member(artifact, run, f'{suite}-abi.jsonl', 4 << 20)
        count = len(list(abi_cases(suite)))
        lines = raw.split(b'\n', count)
        if lines[-1] == b'':
            lines.pop()
        require(len(lines) == count and all(0 < len(line) <= 65536 for line in lines))
        reports[key] = [json.loads(line, object_pairs_hook=unique) for line in lines]
    return collect_abi(revision, reports, repo)


def measure(repo, revision):
    require(re.fullmatch('[0-9a-f]{40}', revision))
    listing = json.loads(api(f'workflows/ci.yml/runs?branch=main&event=push&head_sha={revision}&per_page=1'))
    run, = listing['workflow_runs']
    require(run['repository']['full_name'] == run['head_repository']['full_name'] == REPO
            and run['repository']['id'] == run['head_repository']['id']
            and run['path'] == '.github/workflows/ci.yml' and run['event'] == 'push'
            and run['head_branch'] == 'main' and run['head_sha'] == revision
            and run['status'] == 'completed' and run['conclusion'] == 'success'
            and type(run['id']) is int and run['id'] > 0
            and re.fullmatch(r'\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z', run['updated_at']))
    listing = json.loads(api(f'runs/{run["id"]}/artifacts?per_page=100'))
    require(len(listing['artifacts']) == listing['total_count'])
    reports = {}
    for artifact in listing['artifacts']:
        key = artifact['name']
        if key in HOSTS:
            require(key not in reports)
            reports[key] = json.loads(read_member(artifact, run, 'report.json', MAX_REPORT))
    current = dict(revision=revision, run=run['id'], date=run['updated_at'],
                   results=collect(inventory(repo), revision, reports))
    try:
        current['controls'] = collect_controls(control_inventory(repo), revision, reports)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C++26 controls for this checkout', file=sys.stderr)
    try:
        from .c23_gate_reports import collect_gate
        gate, = (item for item in listing['artifacts'] if item['name'] == 'c23-corpus-linux-x86_64')
        current['gate'] = collect_gate(repo, revision, download_archive(gate, run))
    except (OSError, EOFError, subprocess.SubprocessError, zipfile.BadZipFile, RuntimeError, zlib.error,
            ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C23 profiles for this checkout', file=sys.stderr)
    try:
        current['native_abi'] = native_abi(repo, revision, listing['artifacts'], run)
    except (OSError, EOFError, subprocess.SubprocessError, zipfile.BadZipFile, RuntimeError, zlib.error,
            ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified native ABI reports for this checkout', file=sys.stderr)
    return current


def fetch(repo, revision):
    try:
        return measure(repo, revision)
    except (OSError, EOFError, subprocess.SubprocessError, zipfile.BadZipFile, RuntimeError, zlib.error,
            ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C23 reports for this checkout', file=sys.stderr)
        return None
