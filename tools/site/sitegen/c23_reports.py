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
from tests.driver.discover import C23_ROOTS, kind_of  # noqa: E402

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
    tests = repo / 'tests'
    return {p.relative_to(tests).as_posix(): kind_of(p)
            for root in C23_ROOTS for p in (tests / root).rglob('*.c')
            if p.is_file() and not p.is_symlink() and p.resolve().is_relative_to(tests / root) and kind_of(p)}


def verify_steps(name, kind, code, steps):
    require(isinstance(steps, list) and all(isinstance(s, str) for s in steps))
    if code not in ('PASS', 'XPASS'):
        return
    if kind == 'preprocess':
        require(any(s.startswith(f'ycxx -E {Path(name).name} exit 0 ') for s in steps))
    elif kind == 'run':
        # The driver's verdict checks the expected exit status (which can be nonzero).
        require(len(steps) == 2 and steps[0].startswith('build exit 0 ') and
                re.fullmatch(r'run exit [0-9]+ [0-9]+\.[0-9]+s', steps[1]))
    else:
        status = 1 if kind == 'reject' else 0
        require(any(s.startswith(f'syntax exit {status} ') for s in steps))


def collect(expected, revision, reports):
    """Reject partial or overlapping shards. Keep only checkout names and enumerated verdicts."""
    require(re.fullmatch('[0-9a-f]{40}', revision) and reports.keys() == HOSTS.keys() and expected)
    for name, kind in expected.items():
        require(re.fullmatch(r'(?:own|wg14)/c23/(?:[a-zA-Z0-9_-][a-zA-Z0-9_.-]*/)*[a-zA-Z0-9_-][a-zA-Z0-9_.-]*\.c', name)
                and kind_of(Path(name)) == kind)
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
            name = test['name']
            if test.get('standard') != 'c23' and not name.endswith('.c'):
                continue
            require(name in expected and name not in rows and test.get('standard') == 'c23'
                    and test.get('kind') == expected[name] and test.get('code') in VERDICTS)
            verify_steps(name, expected[name], test['code'], test.get('steps'))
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
    return dict(revision=revision, run=run['id'], date=run['updated_at'],
                results=collect(inventory(repo), revision, reports))


def fetch(repo, revision):
    try:
        return measure(repo, revision)
    except (OSError, EOFError, subprocess.SubprocessError, zipfile.BadZipFile, RuntimeError, zlib.error,
            ValueError, TypeError, KeyError, AttributeError, IndexError):
        print('site: no complete verified C23 reports for this checkout', file=sys.stderr)
        return None
