"""Exact-checkout C23 driver results from one main CI run (#3428)."""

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


def read_report(artifact, run):
    ref = artifact['workflow_run']
    require(ref['id'] == run['id'] and ref['head_sha'] == run['head_sha'] and ref['head_branch'] == 'main'
            and ref['head_repository_id'] == ref['repository_id'] == run['repository']['id']
            and artifact['expired'] is False and 0 < artifact['size_in_bytes'] <= MAX_ARCHIVE
            and type(artifact['id']) is int and artifact['id'] > 0)
    data = api(f'artifacts/{artifact["id"]}/zip', artifact['size_in_bytes'])
    require(len(data) == artifact['size_in_bytes'] and 'sha256:' + hashlib.sha256(data).hexdigest() == artifact['digest'])
    # Read one member in memory. Never extract paths from the archive.
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        require(archive.namelist().count('report.json') == 1)
        entry = archive.getinfo('report.json')
        require(entry.orig_filename == 'report.json' and entry.file_size <= MAX_REPORT
                and entry.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED))
        # Bound the inflated bytes independently of the size declared by the ZIP.
        with archive.open(entry) as member:
            raw = member.read(MAX_REPORT + 1)
        require(len(raw) == entry.file_size)
        return json.loads(raw)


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
            reports[key] = read_report(artifact, run)
    current = dict(revision=revision, run=run['id'], date=run['updated_at'],
                   results=collect(inventory(repo), revision, reports))
    try:
        current['controls'] = collect_controls(control_inventory(repo), revision, reports)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C++26 controls for this checkout', file=sys.stderr)
    return current


def fetch(repo, revision):
    try:
        return measure(repo, revision)
    except (OSError, EOFError, subprocess.SubprocessError, zipfile.BadZipFile, RuntimeError, zlib.error,
            ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C23 reports for this checkout', file=sys.stderr)
        return None
