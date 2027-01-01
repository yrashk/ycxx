#!/usr/bin/env python3
"""Check the first C23 publication and the CI report refresh offline (#3428)."""

from collections import Counter
from contextlib import redirect_stderr
from copy import deepcopy
from hashlib import sha256
from io import BytesIO, StringIO
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import zipfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sitegen import c23, c23_reports  # noqa: E402


revision = '4dbf7fe7e3328a628182b210270016ee83893e56'
checkout = 'a' * 40
page, data = c23.page(checkout)
assert (page.path, page.nav) == ('c23/', 'c23')
assert json.loads(json.dumps(data)) == data
assert data['revision'] == revision and data['checkout'] == checkout

jobs = 'https://github.com/yrashk/ycxx/actions/runs/50001724966/job/'
assert data['hosts'] == {
    'linux-x86_64': [jobs + '154129394852'],
    'linux-arm64': [jobs + '154129395118'],
    'darwin-arm64': [jobs + '154142733222', jobs + '154142733229'],
}, data['hosts']

# The two macOS shards together give the same 59 distinct regular driver
# results as each Linux host. Preserve the exact names even on a checkout
# that adds more cases, and keep separately run native tests out of this set.
cases = data['cases']
assert len({case['name'] for case in cases}) == len(cases) == 59
counts = Counter((case['stage'], case['outcome']) for case in cases)
assert counts == {('preprocess', 'PASS'): 13, ('syntax', 'UNSUPPORTED'): 31, ('run', 'UNSUPPORTED'): 15}, counts
rows = sorted(f"{case['outcome']} {case['name']}" for case in cases)
assert sha256('\n'.join(rows).encode()).hexdigest() == '2fe30c1b1f752f47e28bd0312682e677cfe7770eede72ce21ede6febf5d42494'

for text in (page.body, page.markdown):
    for name in ('unit.pipeline_c23_address_call', 'unit.linux_c23_native', 'unit.linux_c23_peers'):
        assert name in text, name

for case in cases:
    name = case['name']
    assert (case['stage'] == 'run') == name.endswith('.run.c'), name
    source = f'/blob/{revision}/tests/{name}'
    assert source in page.body and source in page.markdown, name

assert 'data/c23-coverage.json' in page.body
assert 'guides/c23/' in page.body
assert data.get('current') is None
with patch.object(c23_reports, 'api', side_effect=OSError('offline')), redirect_stderr(StringIO()):
    missing = c23_reports.fetch(Path.cwd(), checkout)
    assert missing is None and c23.page(checkout, missing) == (page, data)

# An offline build has only the dated snapshot. A complete later run can
# have a different inventory and different observed outcomes on each host.
pp = 'own/c23/new.pp.c'
reject = 'wg14/c23/constraint.reject.c'
run = 'own/c23/new.run.c'
expected = {pp: ('preprocess', (), None), reject: ('reject', (), None), run: ('run', ('build',), None)}
x86 = 'test-logs-linux-x86_64'
arm = 'test-logs-linux-arm64'
mac1 = 'test-logs-macos-arm64-shard-1'
mac2 = 'test-logs-macos-arm64-shard-2'
version = f'ycxx 0.0.1 (git {checkout[:9]}, 2026-12-17)'
unsafe = '<script>alert(1)</script>'


def report(host, rows):
    meta = {'compiler under test': 'ycxx', 'revision': checkout, 'dirty': False, 'target host': host,
            'ycxx': version, 'ycxx (c23)': version}
    return dict(meta=meta, tests=[dict(name=name, standard='c23', kind=expected[name][0], steps=steps,
                                       code=code, output=unsafe) for name, code, steps in rows])


def fixtures():
    passed = (pp, 'PASS', ['ycxx -E new.pp.c exit 0 0.01s'])
    failed = (pp, 'FAIL', ['ycxx -E new.pp.c exit 1 0.01s'])
    gated = (reject, 'UNSUPPORTED', [])
    skipped = (run, 'UNSUPPORTED', [])
    executed = (run, 'PASS', ['build exit 0 0.01s', 'run exit 42 0.01s'])
    return {x86: report('linux-x86_64', [passed, gated, executed]),
            arm: report('linux-arm64', [failed, gated, skipped]),
            mac1: report('darwin-arm64', [gated, skipped]),
            mac2: report('darwin-arm64', [passed])}


reports = fixtures()
reports[x86]['tests'].append(dict(name='own/c23/word.pp.cpp', kind='preprocess', standard='c++26',
                                  code='PASS', steps=['ycxx -E word.pp.cpp exit 0 0.01s']))
observed = c23_reports.collect(expected, checkout, reports)
common = {pp: 'PASS', reject: 'UNSUPPORTED', run: 'UNSUPPORTED'}
assert observed == {'linux-x86_64': common | {run: 'PASS'},
                    'linux-arm64': common | {pp: 'FAIL'},
                    'darwin-arm64': common}
current = dict(revision=checkout, run=1234, date='2026-12-17T02:03:04Z', results=observed)
assert c23.page(checkout, current | {'revision': revision}) == (page, data)
fresh, combined = c23.page(checkout, current)
assert combined['current'] == current
assert combined['cases'] == cases and combined['revision'] == revision
assert unsafe not in json.dumps(combined)
for text in (fresh.body, fresh.markdown):
    assert unsafe not in text and '/actions/runs/1234' in text
    assert f'/blob/{checkout}/tests/{pp}' in text
    assert text.count('Linux x86-64 · 1 PASS') == 2
    assert text.count('Linux Arm64 · 1 FAIL') == 1
    assert text.count('macOS Arm64 · 1 UNSUPPORTED') == 2
    assert f'/blob/{revision}/tests/{cases[0]["name"]}' in text


def invalid(reports, inventory=expected):
    try:
        c23_reports.collect(inventory, checkout, reports)
    except ValueError:
        return
    raise AssertionError('accepted invalid C23 evidence')


bad = fixtures()
bad[x86]['tests'][2]['steps'].pop()
invalid(bad)
bad = fixtures()
del bad[mac2]
invalid(bad)
bad = fixtures()
bad[x86]['tests'].pop()
invalid(bad)
bad = fixtures()
bad[mac2]['tests'].append(bad[mac1]['tests'][0])
invalid(bad)
bad = fixtures()
bad[x86]['tests'].append(bad[x86]['tests'][0])
invalid(bad)
for key, value in [('revision', revision), ('dirty', True), ('target host', 'linux-arm64'),
                   ('compiler under test', 'clang'), ('ycxx (c23)', version.replace(checkout[:9], revision[:9]))]:
    bad = fixtures()
    bad[mac1]['meta'][key] = value
    invalid(bad)
for key, value in [('code', 'MAYBE'), ('standard', 'c++26'), ('steps', []), ('kind', 'accept')]:
    bad = fixtures()
    bad[x86]['tests'][0][key] = value
    invalid(bad)

# Don't rely on inventory equality alone to protect generated links.
for name in ('own/c23/../outside.pp.c', 'own/c23/<img>.pp.c'):
    bad = fixtures()
    for shard in bad.values():
        for row in shard['tests']:
            if row['name'] == pp:
                row['name'] = name
    invalid(bad, {name: expected[pp], reject: expected[reject], run: expected[run]})

# The checkout decides the compiler, count and order of peer compilations.
with TemporaryDirectory() as directory:
    repo = Path(directory)
    for name in expected:
        path = repo / 'tests' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    assert c23_reports.inventory(repo) == expected
    case = repo / 'tests' / run
    case.with_name('provider.cpp').touch()
    case.with_name('other.c').touch()
    sources = '// PEER: provider.cpp\n// PEER: other.c\n'
    case.write_text(sources)
    paired = c23_reports.inventory(repo)
    first = 'clang -c provider.cpp exit 0 0.01s'
    second = 'clang -c other.c exit 0 0.05s'
    terminal = fixtures()[x86]['tests'][2]['steps']
    good = fixtures()
    good[x86]['tests'][2]['steps'] = [first, second, *terminal]
    assert c23_reports.collect(paired, checkout, good) == observed
    invalid(good)  # Standalone runs cannot claim peer steps.
    for steps in (terminal, [first, *terminal], [second, first, *terminal], [first, first, *terminal],
                  [first, second, second, *terminal], [first, second], [first, second, terminal[1]],
                  [first, second, terminal[0]], [first, second, *reversed(terminal)],
                  [first, second, 'build exit 1 0.01s', terminal[1]]):
        bad = fixtures()
        bad[x86]['tests'][2]['steps'] = steps
        invalid(bad, paired)
    for wrong in ('apple-clang -c provider.cpp', 'clang -c ../provider.cpp', 'clang -c providerXcpp',
                  'clang -c missing.cpp', 'clang -c provider.cpp -o extra.o'):
        bad = fixtures()
        bad[x86]['tests'][2]['steps'] = [f'{wrong} exit 0 0.01s', second, *terminal]
        invalid(bad, paired)
    for status in ('exit 1 0.01s', 'exit 0 0.01s extra', 'exit 0'):
        bad = fixtures()
        bad[x86]['tests'][2].update(code='XPASS', steps=[first, f'clang -c other.c {status}', *terminal])
        invalid(bad, paired)
    case.write_text('// PEER-WITH: apple-clang\n' + sources)
    apple = c23_reports.inventory(repo)
    invalid(good, apple)
    good[x86]['tests'][2]['steps'] = ['apple-' + first, 'apple-' + second, *terminal]
    invalid(good, apple)  # The driver can only select Apple Clang on Darwin.
    good[mac1]['tests'][1].update(code='PASS', steps=good[x86]['tests'][2]['steps'])
    good[x86]['tests'][2].update(code='UNSUPPORTED', steps=[])
    assert c23_reports.collect(apple, checkout, good) == observed | {
        'linux-x86_64': common, 'darwin-arm64': common | {run: 'PASS'}}
    case.with_name('alias.cpp').symlink_to('provider.cpp')
    for malformed in ('// PEER: alias.cpp\n', '// PEER: ../provider.cpp\n', '// PEER: /provider.cpp\n', '// PEER: absent.c\n',
                      '// PEER-WITH: gcc\n' + sources, '// PEER-WITH: clang\n' * 2 + sources):
        case.write_text(malformed)
        try:
            c23_reports.inventory(repo)
        except ValueError:
            continue
        raise AssertionError('accepted invalid checkout peer directives')

    # Preserve declaration order even when it differs from filename order.
    # The wrapper and the textual header supply no objects to the link.
    case.with_name('entry.c').touch()
    case.with_name('api.h').touch()
    units = '// DRAFT-UNIT: other.c\n// DRAFT-UNIT: api.h @include\n// DRAFT-UNIT: entry.c\n'
    case.write_text(units + '// EXIT: 42\n')
    ordered = c23_reports.inventory(repo)
    other = 'compile other.c exit 0 0.01s'
    entry = 'compile entry.c exit 0 0.02s'
    link = 'link exit 0 0.03s'
    execute = terminal[1]
    good = fixtures()
    good[x86]['tests'][2]['steps'] = [other, entry, link, execute]
    assert c23_reports.collect(ordered, checkout, good) == observed
    invalid(good)  # A standalone case cannot claim an ordered build.
    invalid(fixtures(), ordered)
    for steps in ([entry, link, execute], [other, link, execute], [entry, other, link, execute],
                  [other, other, link, execute], [other, entry, entry, link, execute],
                  [other, 'compile api.h exit 0 0.01s', entry, link, execute],
                  ['compile new.run.c exit 0 0.01s', other, entry, link, execute],
                  ['compile otherXc exit 0 0.01s', entry, link, execute],
                  ['compile other.c exit 1 0.01s', entry, link, execute],
                  [other, 'compile entry.c exit 0', link, execute],
                  [other, entry, 'link exit 1 0.03s', execute],
                  [other, entry, link + ' extra', execute],
                  [other, entry, execute], [other, entry, link], [other, entry, execute, link],
                  [other, entry, link, link, execute], [other, entry, link, execute, execute]):
        bad = fixtures()
        bad[x86]['tests'][2]['steps'] = steps
        invalid(bad, ordered)
    # Only the expected exit changes. The same ordered steps must match the checkout.
    case.write_text(units)
    default_exit = c23_reports.inventory(repo)
    zero = fixtures()
    zero[x86]['tests'][2]['steps'] = [other, entry, link, 'run exit 0 0.01s']
    assert c23_reports.collect(default_exit, checkout, zero) == observed
    invalid(zero, ordered)
    invalid(good, default_exit)
    case.with_name('alias.c').symlink_to('entry.c')
    for companions in (('absent.c',), ('alias.c',), ('../entry.c',), ('provider.cpp',),
                       ('entry.c', 'entry.c'), ('entry.c', 'api.h'), ('entry.c', 'api.h @header'),
                       ('entry.c', 'absent.h @include'), ('api.h @include',)):
        case.write_text(''.join(f'// DRAFT-UNIT: {unit}\n' for unit in companions))
        try:
            c23_reports.inventory(repo)
        except ValueError:
            continue
        raise AssertionError(f'accepted invalid checkout companions {companions}')


# Exercise the network boundary with synthetic GitHub responses. An unrelated
# run, a swapped archive or a corrupt member leaves the historical page intact.
def refresh(run_change=None, artifact_change=None, bad_zip=False, nul_suffix=False, *, repo=None, reports=None):
    repository = dict(id=7, full_name='yrashk/ycxx')
    run = dict(id=1234, head_branch='main', event='push', path='.github/workflows/ci.yml',
               head_sha=checkout, repository=repository, head_repository=repository,
               status='completed', conclusion='success', updated_at=current['date'])
    run.update(run_change or {})
    origin = dict(id=1234, head_branch='main', head_sha=checkout, repository_id=7, head_repository_id=7)
    listing, blobs = [], {}
    if reports is None:
        reports = fixtures()
    for i, (key, report_data) in enumerate(reports.items(), 1):
        buf = BytesIO()
        with zipfile.ZipFile(buf, 'w') as z:
            z.writestr('report.jsonX' if nul_suffix else 'report.json', json.dumps(report_data))
        blob = b'invalid' if bad_zip else buf.getvalue()
        if nul_suffix:
            blob = blob.replace(b'report.jsonX', b'report.json\0')
        blobs[f'artifacts/{i}/zip'] = blob
        listing.append(dict(id=i, name=key, size_in_bytes=len(blob), expired=False, workflow_run=origin,
                            digest='sha256:' + sha256(blob).hexdigest()))
    listing[0].update(artifact_change or {})

    def response(path, *args):
        if path.startswith('workflows/ci.yml/runs?'):
            return json.dumps(dict(workflow_runs=[run]))
        if path.startswith('runs/1234/artifacts?'):
            return json.dumps(dict(artifacts=listing, total_count=4))
        return blobs[path]

    with patch.object(c23_reports, 'api', response), redirect_stderr(StringIO()):
        if repo is not None:
            return c23_reports.measure(repo, checkout)
        with patch.object(c23_reports, 'inventory', return_value=expected):
            return c23_reports.fetch(Path.cwd(), checkout)


assert refresh() == current
for mutation in ({'event': 'pull_request'}, {'head_branch': 'topic'}, {'head_sha': revision},
                 {'path': '.github/workflows/pages.yml'}, {'head_repository': {'full_name': 'outside/ycxx'}},
                 {'conclusion': 'cancelled'}, {'updated_at': unsafe}):
    assert refresh(run_change=mutation) is None
for mutation in ({'expired': True}, {'digest': 'sha256:' + '0' * 64}, {'size_in_bytes': 1 << 30}):
    assert refresh(artifact_change=mutation) is None
assert refresh(bad_zip=True) is None
with patch.object(c23_reports, 'MAX_REPORT', 5):
    assert refresh() is None
assert refresh(nul_suffix=True) is None
with patch.object(zipfile.ZipExtFile, 'read', side_effect=EOFError):
    assert refresh() is None

# A short read can still be valid JSON. Verify the size independently of parsing.
read = zipfile.ZipExtFile.read


def bounded(member, n=-1):
    assert n == c23_reports.MAX_REPORT + 1
    return read(member, n)


with patch.object(zipfile.ZipExtFile, 'read', bounded):
    assert refresh() == current
with patch.object(zipfile.ZipExtFile, 'read', lambda member, n: bounded(member, n).replace(b': ', b':', 1)):
    assert refresh() is None


# C++ controls are a separate, complete checkout inventory (#4927). The
# C driver's provider.cpp is a peer input, never an independent observation.
def check_controls(repo):
    accept = 'own/c23/types/same.accept.cpp'
    negative = 'own/c23/types/same.reject.cpp'
    macro = 'own/c23/word.pp.cpp'
    program = 'own/c23/new.run.cpp'
    for name in (*expected, accept, negative, macro, program, 'own/c23/observer.c', 'own/c23/provider.cpp'):
        path = repo / 'tests' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    (repo / 'tests' / run).write_text('// PEER: provider.cpp\n')
    (repo / 'tests' / program).write_text('// PEER: observer.c\n')
    reports = fixtures()
    reports[x86]['tests'][2]['steps'].insert(0, 'clang -c provider.cpp exit 0 0.01s')
    assert refresh(repo=repo, reports=reports) == current

    def control(name, kind, *steps, code='PASS'):
        return dict(name=name, kind=kind, standard='c++26', code=code, steps=list(steps), output=unsafe)

    yes = control(accept, 'accept', 'syntax exit 0 0.01s')
    no = control(negative, 'reject', 'syntax exit 1 0.01s')
    word = control(macro, 'preprocess', 'ycxx -E word.pp.cpp exit 0 0.01s')
    executed = control(program, 'run', 'clang -c observer.c exit 0 0.01s', 'build exit 0 0.01s', 'run exit 0 0.01s')
    reports[x86]['tests'].extend([yes, no, word, executed])
    reports[arm]['tests'].extend([yes, no, word, control(program, 'run', 'build exit 1 0.01s', code='FAIL')])
    reports[mac1]['tests'].extend([yes, no])
    reports[mac2]['tests'].extend([word, control(program, 'run', code='UNSUPPORTED')])
    controls = {host: {accept: 'PASS', negative: 'PASS', macro: 'PASS', program: code}
                for host, code in [('linux-x86_64', 'PASS'), ('linux-arm64', 'FAIL'), ('darwin-arm64', 'UNSUPPORTED')]}
    measured = refresh(repo=repo, reports=reports)
    assert measured == current | {'controls': controls}, measured
    rendered, payload = c23.page(checkout, measured)
    assert payload['current'] == measured and payload['clause_map'] == combined['clause_map']
    assert c23.page(checkout, measured | {'revision': revision}) == (page, data)
    for text in (rendered.body, rendered.markdown):
        assert 'C++26 controls' in text and '4 controls · 3 PASS, 1 UNSUPPORTED' in text
        assert 'provider.cpp' not in text and unsafe not in text
    for text in (fresh.body, fresh.markdown):
        assert 'verified control results are unavailable' in text

    # A single missing, overlapping or inconsistent control invalidates
    # the whole control matrix, preserving all three measured C hosts.
    bad = deepcopy(reports)
    bad[arm]['tests'].pop()
    assert refresh(repo=repo, reports=bad) == current
    bad = deepcopy(reports)
    bad[mac2]['tests'].append(yes)
    assert refresh(repo=repo, reports=bad) == current
    for changes in (dict(kind='accept'), dict(standard='c23'), dict(name='own/c23/missing.run.cpp'),
                    dict(code='MAYBE'), dict(steps=executed['steps'][1:]),
                    dict(steps=['clang -c provider.cpp exit 0 0.01s', *executed['steps'][1:]]),
                    dict(code='XPASS', steps=executed['steps'][:-1])):
        bad = deepcopy(reports)
        bad[x86]['tests'][-1].update(changes)
        assert refresh(repo=repo, reports=bad) == current, changes
    for row, step in ((yes, 'syntax exit 0 0.01s extra'), (no, 'syntax exit 0 0.01s'),
                      (word, 'ycxx -E other.pp.cpp exit 0 0.01s')):
        bad = deepcopy(reports)
        tests = bad[x86]['tests']
        tests[tests.index(row)]['steps'] = [step]
        assert refresh(repo=repo, reports=bad) == current, step


with TemporaryDirectory() as directory:
    check_controls(Path(directory))


def check_clause_map():
    import tomllib

    # Use the checked-in draft inventory independently of regular test discovery.
    inventory = Path(__file__).resolve().parents[2] / 'docs/c23-clauses.toml'
    clauses = tomllib.loads(inventory.read_text())['clauses']
    references = Counter('own/c23/' + path for clause in clauses for path in clause.get('tests', []))
    absent = data['clause_map']
    assert absent['revision'] == checkout and absent['draft'] == 'WG14 N3220'
    assert absent['reconciliation'] == 'pending'
    assert len(absent['clauses']) == len(clauses)
    for source, entry in zip(clauses, absent['clauses']):
        assert (entry['id'], entry['title']) == (source['id'], source['title'])
        assert entry['tests'] == sorted('own/c23/' + t for t in set(source.get('tests', [])))

    unknown = dict.fromkeys(data['hosts'], 'UNMEASURED')
    assert absent['cases'] == dict.fromkeys(references, unknown)
    assert absent['wg14'] == {}
    # A historical pass must never fill a missing current observation.
    old_pass = next(c['name'] for c in cases if c['outcome'] == 'PASS' and c['name'] in references)
    shared = 'own/c23/first-native/link/c-to-c/increment.run.c'
    assert references[shared] > 1
    example = shared.replace('own/', 'wg14/', 1)
    codes = {'linux-x86_64': 'PASS', 'linux-arm64': 'FAIL', 'darwin-arm64': 'UNSUPPORTED'}
    # Supply only part of the mapping. Include an unmapped own case and a
    # WG14 example whose relative path collides with a mapped fixture.
    reports = {host: {shared: code, example: 'PASS', run: 'PASS'} for host, code in codes.items()}
    measured = current | {'results': reports}
    stale_page, stale = c23.page(checkout, measured | {'revision': revision})
    assert stale['clause_map'] == absent and stale_page == page
    rendered, payload = c23.page(checkout, measured)
    mapping = payload['clause_map']
    assert mapping['clauses'] == absent['clauses']
    assert mapping['cases'] == absent['cases'] | {shared: codes}
    assert mapping['wg14'] == {example: dict.fromkeys(codes, 'PASS')}
    assert 'own/c23/first-native/link/c-to-c' not in mapping['cases']
    for name in (old_pass, 'own/c23/procedural/mixed',
                 'own/c23/structures/mixed'):
        assert mapping['cases'][name] == unknown, name

    # Each clause links to its fixture. Stage totals count the fixture once.
    source = f'/blob/{checkout}/tests/{shared}'
    assert page.body.count(source) == references[shared]
    assert rendered.body.count(source) == references[shared] + 1
    for clause in mapping['clauses']:
        if shared in clause['tests']:
            anchor = 'clause-' + clause['id']
            assert f'id="{anchor}"' in rendered.body and f'#{anchor})' in rendered.markdown
    missing_runs = sum(n.endswith('.run.c') for n in references) - 1
    missing_cell = f'{missing_runs} UNMEASURED'
    totals = [f'1 PASS, {missing_cell}', f'1 FAIL, {missing_cell}', f'{missing_cell}, 1 UNSUPPORTED']
    assert '<th>Run</th><td>' + '</td><td>'.join(totals) + '</td>' in rendered.body
    assert '| Run | ' + ' | '.join(totals) + ' |' in rendered.markdown
    for text in (page.body, page.markdown):
        own = text.split('Mapped YCXX fixtures · ', 1)[1].split('WG14 observed cases · ', 1)[0]
        assert 'UNMEASURED' in own and 'PASS' not in own
    for text in (rendered.body, rendered.markdown):
        assert 'WG14 N3220' in text and 'pending' in text
        assert source in text and f'/blob/{checkout}/tests/{example}' in text
        own = text.split('Mapped YCXX fixtures · ', 1)[1].split('WG14 observed cases · ', 1)[0]
        assert own.startswith(str(len(references)))
        assert own.count('1 PASS') == 1 and own.count('1 FAIL') == 1 and own.count('1 UNSUPPORTED') == 1
        assert 'WG14 observed cases · 1' in text


check_clause_map()
print('site C23 evidence: ok')
