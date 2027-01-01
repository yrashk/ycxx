#!/usr/bin/env python3
"""Exercise the six native C23 ABI reports offline (#4943, #4997)."""

from hashlib import sha256
from io import BytesIO
from itertools import product
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sitegen import c23, c23_reports  # noqa: E402
from sitegen.c23_reports import collect_abi  # noqa: E402


revision = 'a' * 40
targets = {'linux-x86_64': 'x86_64-pc-linux-gnu', 'linux-arm64': 'aarch64-unknown-linux-gnu',
           'darwin-arm64': 'arm64-apple-darwin'}
# Keep this inventory independent of the publisher. A missing case on either side must fail.
legacy = {
    'record': {
        'value_bit_fields': ('values.run.c', 'values.h'),
        'array_transport': ('transport.run.c', 'provider.h'),
        'pointer_transport': ('transport.run.c', 'provider.h'),
        'nested_transport': ('transport.run.c', 'provider.h'),
        'union_transport': ('transport.run.c', 'provider.h'),
        'union_bit_fields': ('union.run.c', 'access.h'),
        'record_factory_callback': ('factory.run.c', 'factory.h'),
    },
    'callback': {name: ('mixed.run.c', 'provider.h', 'checks.h')
                 for name in ('callback-storage', 'linked-callbacks', 'callback-parameter-bounds')},
}
additions = {
    'record': {
        'record_call_init': ('read.run.c', 'read.h'),
        'record_call_assign': ('assign.run.c', 'assign.h'),
        'record_call_arg': ('dispatch.run.c', 'dispatch.h'),
        'record_call_return': ('forward.run.c', 'forward.h'),
        'bool_bit_fields': ('bool.run.c', 'access.h'),
    },
    'callback': {
        'wide-record-callbacks': ('dispatch.run.c', 'dispatch.h', 'caller.h', 'handlers.h'),
    },
}
cases = {suite: legacy[suite] | additions[suite] for suite in legacy}


def digest(text):
    return sha256(text.encode()).hexdigest()


def result(host, suite, name, peer, opt, provider, consumer, profile='', mode='peer'):
    target = targets[host]
    darwin = host == 'darwin-arm64'
    source, *headers = cases[suite][name]
    inputs = {path: digest(name + '/' + path) for path in (source, 'observer.cpp', *headers, 'api.h')}
    objects, commands, versions = {}, {}, {}
    native = ['/build/bin/ycxx', 'cxx', '--target=' + target, '-nostdinc', '-fcompat=' + profile]
    for src, compiler, lang, gcc, clang in ((source, provider, 'c', 'gcc', 'clang'),
                                             ('observer.cpp', consumer, 'c++', 'g++', 'clang++')):
        obj = Path(src).stem + '.o'
        if compiler == 'ycxx':
            versions['ycxx'] = f'ycxx 0.0.1 (git {revision[:9]}, 2026-12-17)'
            driver = native
        else:
            exe = gcc if peer == 'gcc' else clang
            versions[lang] = f'{gcc} (GCC) 16.2.0' if peer == 'gcc' else 'clang version 23.1.8'
            driver = ['/bin/' + exe, opt, '-std=' + lang + ('23' if lang == 'c' else '26'),
                      '-pedantic-errors', '-nostdinc', '-fno-lto']
            if peer == 'clang' and not darwin:
                driver.append('-fno-addrsig')
        commands[src] = [*driver, '-c', src, '-o', obj]
        objects[obj] = digest(target + inputs[src] + ' '.join(driver))
    link = native if consumer == 'ycxx' else [commands['observer.cpp'][0]]
    flags = [] if darwin else ['-nostdlib' if consumer == 'ycxx' else '-no-pie']
    commands['link'] = [*link, *flags, *objects, '-o', 'program']
    commands['run'] = ['./program']
    row = dict(revision=revision, target=target, kind='peer' if mode == 'peer' else 'abi',
               name=name, wide=False, peer=peer, opt=opt, provider=provider, consumer=consumer,
               profile=profile, mode=mode, inputs=inputs, objects=objects, versions=versions,
               commands=commands, status=dict.fromkeys(commands, 0), stage='run', diagnostics={},
               sha256=digest(''.join(objects.values())), passed=True)
    if mode != 'peer':
        row['compiler_sha256'] = digest(host + revision)
    if mode == 'resident':
        row['pid'] = 321
    return row


def matrix(suite, host):
    for peer, opt, name in product(('gcc', 'clang'), ('-O0', '-O2'), cases[suite]):
        yield result(host, suite, name, peer, opt, peer, peer)
        for profile, mode in product(('spec', 'gcc', 'clang'), ('cold', 'resident')):
            yield result(host, suite, name, peer, opt, peer, 'ycxx', profile, mode)
            yield result(host, suite, name, peer, opt, 'ycxx', peer, profile, mode)


reports = {f'c23-{suite}-abi-{host}': list(matrix(suite, host)) for suite, host in product(cases, targets)}
expected = {suite: {host: dict(passed=n, total=n) for host in targets}
            for suite, n in (('record', 624), ('callback', 208))}
assert collect_abi(revision, reports) == expected


def invalid(data):
    try:
        collect_abi(revision, data)
    except ValueError:
        return
    raise AssertionError('accepted inconsistent native ABI evidence')


# A complete former inventory is stale even when all six reports agree.
invalid({key: [row for row in rows if row['name'] in legacy[key.split('-')[1]]]
         for key, rows in reports.items()})
for suite, added in additions.items():
    key = f'c23-{suite}-abi-linux-x86_64'
    rows = reports[key]
    for name, (_, *headers) in added.items():
        invalid(reports | {key: [row for row in rows if row['name'] != name]})
        index = next(i for i, row in enumerate(rows) if row['name'] == name)
        for header in headers:
            inputs = rows[index]['inputs'].copy()
            del inputs[header]
            broken = rows.copy()
            broken[index] = rows[index] | dict(inputs=inputs)
            invalid(reports | {key: broken})


key = 'c23-callback-abi-darwin-arm64'
rows = reports[key]
last = rows[-1]
invalid({name: rows for name, rows in reports.items() if name != key})
invalid(reports | {key: rows[:-1]})
invalid(reports | {key: rows + [last]})
invalid(reports | {key: rows[:-1] + [rows[0]]})  # Same count, duplicate control and missing resident case.
invalid(reports | {key: reports['c23-callback-abi-linux-arm64']})
invalid(reports | {key: rows[:-1] + [None]})


def replace_last(**changes):
    return reports | {key: rows[:-1] + [last | changes]}


for change in (dict(revision='b' * 40), dict(target=targets['linux-arm64']), dict(name='unknown'),
               dict(opt='-O3'), dict(mode='cold'), dict(profile='unknown'), dict(peer='ycxx'),
               dict(provider=last['consumer']), dict(wide=True), dict(passed=1), dict(stage='link'),
               dict(status={}), dict(sha256='truncated'), dict(error='run failed')):
    invalid(replace_last(**change))
for stage in last['status']:
    invalid(replace_last(status=last['status'] | {stage: 1}))
    invalid(replace_last(status={name: rc for name, rc in last['status'].items() if name != stage}))

# An unsuccessful execution counts as an attempt and changes just one host in one suite.
failure = last | dict(passed=False, status=last['status'] | {'run': 1}, error='run failed', command=['./program'])
del failure['pid']
partial = reports | {key: rows[:-1] + [failure]}
attempted = expected | {
    'callback': expected['callback'] | {'darwin-arm64': dict(passed=207, total=208)}}
assert collect_abi(revision, partial) == attempted


# Bind the rows to one main run and to the exact checkout bytes, without a network call.
repository = dict(id=7, full_name='yrashk/ycxx')
run = dict(id=1, head_branch='main', event='push', path='.github/workflows/ci.yml',
           head_sha=revision, repository=repository, head_repository=repository,
           status='completed', conclusion='success', updated_at='2027-01-01T00:00:00Z')
origin = dict(id=1, head_branch='main', head_sha=revision, repository_id=7, head_repository_id=7)


def archive(name, rows):
    buf = BytesIO()
    with zipfile.ZipFile(buf, 'w', compression=zipfile.ZIP_DEFLATED) as bundle:
        with bundle.open(name, 'w') as member:
            for row in rows:
                member.write((json.dumps(row) + '\n').encode())
    return buf.getvalue()


def artifact(number, name, blob):
    return dict(id=number, name=name, workflow_run=origin, expired=False,
                size_in_bytes=len(blob), digest='sha256:' + sha256(blob).hexdigest())


def check_archives(repo):
    root = repo / 'tests/own/c23/expressions'
    for fixtures in cases.values():
        for name, files in fixtures.items():
            folder = root / name
            folder.mkdir(parents=True)
            for path in (*files, 'observer.cpp', 'api.h'):
                (folder / path).write_bytes(f'{name}/{path}'.encode())

    artifacts, blobs = [], {}
    for number, (name, rows) in enumerate(partial.items(), 1):
        suite = name.split('-')[1]
        blob = archive(f'{suite}-abi.jsonl', rows)
        blobs[f'artifacts/{number}/zip'] = blob
        artifacts.append(artifact(number, name, blob))

    def measure(listing):
        with patch.object(c23_reports, 'api', lambda path, *args: blobs[path]):
            return c23_reports.native_abi(repo, revision, listing, run)

    def rejected(listing):
        try:
            assert measure(listing) is None
        except (ValueError, zipfile.BadZipFile):
            pass

    measured = measure(artifacts)
    assert measured == attempted
    first, *rest = artifacts
    rejected(rest)
    rejected([*artifacts, first])
    rejected([first | dict(digest='sha256:' + '0' * 64), *rest])
    rejected([first | dict(workflow_run=origin | dict(id=2)), *rest])

    # Recompute both metadata fields so only the ZIP contents can cause rejection.
    original = blobs['artifacts/1/zip']
    for broken in (archive('callback-abi.jsonl', partial[first['name']]), original[:-12]):
        blobs['artifacts/1/zip'] = broken
        rejected([artifact(1, first['name'], broken), *rest])
    blobs['artifacts/1/zip'] = original

    # All rows agree on their inputs. Only the checkout exposes these stale digests.
    for name, header in (('value_bit_fields', 'values.h'), ('record_call_return', 'forward.h'),
                         ('bool_bit_fields', 'access.h'), ('wide-record-callbacks', 'handlers.h')):
        path = root / name / header
        saved = path.read_bytes()
        path.write_bytes(b'changed checkout contents')
        rejected(artifacts)
        path.write_bytes(saved)
    return measured


with TemporaryDirectory() as directory:
    native = check_archives(Path(directory))

current = dict(revision=revision, run=1, date=run['updated_at'],
               results={host: {'own/c23/new.run.c': 'PASS'} for host in targets},
               controls={host: {'own/c23/new.run.cpp': 'PASS'} for host in targets}, native_abi=native)
page, data = c23.page(revision, current)
assert data['current']['native_abi'] == attempted
for text in (page.body, page.markdown):
    assert 'records 624/624' in text and 'callbacks 207/208' in text
    assert 'callbacks 208/208' in text and 'C++26 controls' in text
