#!/usr/bin/env python3
"""Exercise the native C23 ABI reports offline (#4943, #4997, #5040)."""

from hashlib import sha256
from io import BytesIO
from itertools import product
import json
from pathlib import Path
from shutil import copytree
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
cases['short-enum'] = {'short_enum_exchange': ('provider.run.c',)}
cases['stack'] = {
    f'after{count}-{lang}': (f'provider.{lang}', f'caller{count}.{other}', 'provider.h', f'caller{count}.h')
    for count in (8, 9) for lang, other in (('c', 'cpp'), ('cpp', 'c'))
}
packed = Path('tests/daemon/c23_packed')
stack_inputs = {path.name: sha256(path.read_bytes()).hexdigest()
                for path in (Path(__file__).resolve().parents[2] / packed).glob('*') if path.is_file()}
mask62 = ['between', 'last.a[0]', 'last.a[1]', 'last.a[2]', 'end']


def digest(text):
    return sha256(text.encode()).hexdigest()


def result(host, suite, name, peer, opt, provider, consumer, profile='', mode='peer'):
    target = targets[host]
    darwin = host == 'darwin-arm64'
    source, *headers = cases[suite][name]
    if suite == 'stack':
        caller = headers.pop(0)
        inputs = {path: stack_inputs[path] for path in (source, caller, *headers, 'api.h')}
    else:
        caller = 'observer.cpp'
        inputs = {path: digest(name + '/' + path) for path in (source, caller, *headers, 'api.h')}
    objects, commands, versions = {}, {}, {}
    native = ['/build/bin/ycxx', 'cxx', '--target=' + target, '-nostdinc', '-fcompat=' + profile]
    for src, compiler in ((source, provider), (caller, consumer)):
        lang, gcc, clang = ('c', 'gcc', 'clang') if src.endswith('.c') else ('c++', 'g++', 'clang++')
        obj = Path(src).stem + '.o'
        if compiler == 'ycxx':
            versions['ycxx'] = f'ycxx 0.0.1 (git {revision[:9]}, 2026-12-17)'
            driver = native
        else:
            if compiler == 'gcc':
                exe = gcc + '-16'
                versions[lang] = f'{exe} (Homebrew GCC 16.2.0) 16.2.0' if darwin else f'{gcc} (GCC) 16.2.0'
            else:
                exe = clang
                versions[lang] = 'clang version 23.1.5' if darwin else 'clang version 23.1.8'
            driver = ['/bin/' + exe, opt, '-std=' + lang + ('23' if lang == 'c' else '26'),
                      '-pedantic-errors', '-nostdinc', '-fno-lto']
            if compiler == 'clang' and not darwin:
                driver.append('-fno-addrsig')
        commands[src] = [*driver, '-c', src, '-o', obj]
        objects[obj] = digest(target + inputs[src] + ' '.join(driver))
    link = native if consumer == 'ycxx' else [commands[caller][0]]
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
    if suite == 'stack':
        row['stack_mismatches'] = []
        if darwin and (provider == 'gcc') != (consumer == 'gcc'):
            row.update(passed=False, command=['./program'], stack_mismatches=mask62,
                       expected_stack_status=62, error='known Darwin GCC stack disagreement (#5033)')
            row['status']['run'] = 62
    return row


def matrix(suite, host):
    for peer, opt, name in product(('gcc', 'clang'), ('-O0', '-O2'), cases[suite]):
        yield result(host, suite, name, peer, opt, peer, peer)
        if suite == 'stack':
            yield result(host, suite, name, peer, opt, peer, 'gcc' if peer == 'clang' else 'clang')
        for profile, mode in product(('spec', 'gcc', 'clang'), ('cold', 'resident')):
            yield result(host, suite, name, peer, opt, peer, 'ycxx', profile, mode)
            yield result(host, suite, name, peer, opt, 'ycxx', peer, profile, mode)


def totals(peers, mixed, *, failed_peer=0, failed_abi=0):
    return dict(passed=peers + mixed - failed_peer - failed_abi, total=peers + mixed,
                peer=dict(passed=peers - failed_peer, total=peers),
                abi=dict(passed=mixed - failed_abi, total=mixed))


reports = {f'c23-{suite}-abi-{host}': list(matrix(suite, host)) for suite, host in product(cases, targets)}
expected = {suite: {host: totals(peers, mixed) for host in targets}
            for suite, peers, mixed in (('record', 48, 576), ('callback', 16, 192), ('short-enum', 4, 48))}
expected['stack'] = {host: dict(**totals(32, 192), known=0, unexpected=0, statuses={'0': 224}, mismatches={})
                     for host in targets}
# Eight controls in each direction between peers, plus 96 GCC/YCXX runs.
expected['stack']['darwin-arm64'] = dict(
    **totals(32, 192, failed_peer=16, failed_abi=96), known=112, unexpected=0,
    statuses={'0': 112, '62': 112}, mismatches=dict.fromkeys(mask62, 112))
assert collect_abi(revision, reports) == expected


def invalid(data):
    try:
        collect_abi(revision, data)
    except ValueError:
        return
    raise AssertionError('accepted inconsistent native ABI evidence')


# A complete former inventory is stale even when all hosts agree.
invalid({key: rows for key, rows in reports.items() if key.startswith(('c23-record-', 'c23-callback-'))})
former = reports.copy()
for suite, host in product(legacy, targets):
    key = f'c23-{suite}-abi-{host}'
    former[key] = [row for row in reports[key] if row['name'] in legacy[suite]]
invalid(former)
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
    'callback': expected['callback'] | {'darwin-arm64': totals(16, 192, failed_abi=1)}}
assert collect_abi(revision, partial) == attempted


# Exercise both new inventories and the failed resident executions too.
def substitute(key, row, replacement):
    return reports | {key: [replacement if item is row else item for item in reports[key]]}


# Successful commands leave no failing command or runtime output. Only
# resident rows have a daemon PID, even when the cold result is identical.
for suite in cases:
    key = f'c23-{suite}-abi-linux-x86_64'
    cold = next(row for row in reports[key] if row['mode'] == 'cold')
    for change in (dict(command=['./program']), dict(pid=321),
                   dict(diagnostics={'run': dict(stdout='unexpected', stderr='')})):
        invalid(substitute(key, cold, cold | change))


# A failed short-enum execution still needs every receipt up to and including run.
key = 'c23-short-enum-abi-darwin-arm64'
sample = next(row for row in reports[key] if row['mode'] == 'resident')
invalid(substitute(key, sample, sample | dict(passed=False)))
failed = sample | dict(passed=False, status=sample['status'] | {'run': 1}, command=['./program'], error='run failed')
observed = collect_abi(revision, substitute(key, sample, failed))
assert observed['short-enum']['darwin-arm64'] == totals(4, 48, failed_abi=1)
for field in ('stage', 'command', 'commands', 'inputs', 'objects', 'versions', 'sha256', 'compiler_sha256',
              'pid', 'status', 'diagnostics', 'error'):
    invalid(substitute(key, sample, {k: v for k, v in failed.items() if k != field}))
invalid(substitute(key, sample, failed | dict(objects=failed['objects'] | {'observer.o': digest('other')})))


for suite in ('short-enum', 'stack'):
    key = f'c23-{suite}-abi-darwin-arm64'
    rows = reports[key]
    invalid({name: report for name, report in reports.items() if name != key})
    invalid(reports | {key: rows[1:] + [rows[1]]})
    resident = next(row for row in rows if row['mode'] == 'resident')
    obj = next(iter(resident['objects']))
    commands = resident['commands']
    for change in (dict(revision='b' * 40), dict(profile='clang'), dict(pid=322),
                   dict(compiler_sha256=digest('other compiler')), dict(sha256=digest('other program')),
                   dict(objects=resident['objects'] | {obj: digest('other object')}),
                   dict(inputs=resident['inputs'] | {'api.h': digest('other header')}),
                   dict(commands=commands | {'link': commands['link'] + ['-no-pie']})):
        invalid(substitute(key, resident, resident | change))


# The Darwin peer control compiles C++ with GCC and links with the C consumer.
key = 'c23-stack-abi-darwin-arm64'
control = next(row for row in reports[key] if row['name'] == 'after9-cpp' and row['provider'] == 'gcc'
               and row['consumer'] == 'clang')
# A coordinated rewrite can describe a clean run while contradicting the
# independent expectation for this fixture and these exact endpoints.
clean = {k: v for k, v in control.items() if k not in ('command', 'error', 'expected_stack_status')}
clean.update(passed=True, status=control['status'] | {'run': 0}, stack_mismatches=[])
invalid(substitute(key, control, clean))
commands = control['commands']
for field in ('expected_stack_status', 'stack_mismatches', 'command'):
    invalid(substitute(key, control, {k: v for k, v in control.items() if k != field}))
for change in (dict(passed=True), dict(expected_stack_status=61), dict(stack_mismatches=mask62[::-1]),
               dict(status=control['status'] | {'run': 63}),
               dict(versions=control['versions'] | {'c': 'clang version 23.1.8'}),
               dict(commands=commands | {'link': ['/bin/clang++', *commands['link'][1:]]})):
    invalid(substitute(key, control, control | change))

# A different, correctly decoded raw status is an unexpected failure.
for status, fields in ((33, ['first.a[0]', 'end']), (137, ['p9'])):
    changed = control | dict(status=control['status'] | {'run': status}, error='run failed',
                             stack_mismatches=fields)
    observed = collect_abi(revision, substitute(key, control, changed))
    counts = dict.fromkeys(mask62, 111)
    for field in fields:
        counts[field] = counts.get(field, 0) + 1
    assert observed['stack']['darwin-arm64'] == dict(
        **totals(32, 192, failed_peer=16, failed_abi=96), known=111, unexpected=1,
        statuses={'0': 112, '62': 111, str(status): 1}, mismatches=counts)
    invalid(substitute(key, control, changed | dict(stack_mismatches=mask62)))


# Even consistent reports across all hosts cannot transfer a known mask to a new fixture.
invalid({name: [row | dict(inputs=row['inputs'] | {'api.h': digest('replaced')}) for row in rows]
         if name.startswith('c23-stack-') else rows for name, rows in reports.items()})

# Bind the rows to one main run and to the exact checkout bytes, without a network call.
repository = dict(id=7, full_name='yrashk/ycxx')
run = dict(id=1, head_branch='main', event='push', path='.github/workflows/ci.yml',
           head_sha=revision, repository=repository, head_repository=repository,
           status='completed', conclusion='success', updated_at='2027-01-01T00:00:00Z')
origin = dict(id=1, head_branch='main', head_sha=revision, repository_id=7, head_repository_id=7)


def archive(name, rows, *, duplicate=None):
    buf = BytesIO()
    with zipfile.ZipFile(buf, 'w', compression=zipfile.ZIP_DEFLATED) as bundle:
        with bundle.open(name, 'w') as member:
            for index, row in enumerate(rows):
                line = json.dumps(row)
                if index == 0 and duplicate:
                    line = '{' + duplicate + ',' + line[1:]
                member.write((line + '\n').encode())
    return buf.getvalue()


def artifact(number, name, blob):
    return dict(id=number, name=name, workflow_run=origin, expired=False,
                size_in_bytes=len(blob), digest='sha256:' + sha256(blob).hexdigest())


def check_archives(repo):
    root = repo / 'tests/own/c23/expressions'
    copytree(Path(__file__).resolve().parents[2] / packed, repo / packed)
    for suite, fixtures in cases.items():
        if suite == 'stack':
            continue
        for name, files in fixtures.items():
            folder = root / name
            folder.mkdir(parents=True)
            for path in (*files, 'observer.cpp', 'api.h'):
                (folder / path).write_bytes(f'{name}/{path}'.encode())

    artifacts, blobs = [], {}
    for number, (name, rows) in enumerate(partial.items(), 1):
        suite = name.split('-abi-')[0].removeprefix('c23-')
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
    rows = partial[first['name']]
    for broken in (archive('callback-abi.jsonl', rows), original[:-12],
                   archive('record-abi.jsonl', rows, duplicate='"passed":false'),
                   archive('record-abi.jsonl', rows, duplicate='"status":{}')):
        blobs['artifacts/1/zip'] = broken
        rejected([artifact(1, first['name'], broken), *rest])
    blobs['artifacts/1/zip'] = original

    # All rows agree on their inputs. Only the checkout exposes these stale digests.
    for path in (root / 'value_bit_fields/values.h', root / 'record_call_return/forward.h',
                 root / 'bool_bit_fields/access.h', root / 'wide-record-callbacks/handlers.h',
                 root / 'short_enum_exchange/api.h', repo / packed / 'caller9.h'):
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
    assert '52/52' in text and '112/224' in text and '224/224' in text and '#5033' in text
    assert 'peer 16/32' in text and 'mixed 96/192' in text
    assert 'exit 62 × 112' in text and 'between × 112' in text
