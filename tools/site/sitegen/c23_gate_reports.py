"""Recheck the six C23 lanes from a trusted main run before publishing counts (#5039)."""

from collections import Counter
import hashlib
import io
import json
import re
import zipfile
import zlib

from .c23_reports import MAX_ARCHIVE, VERSION, inventory, require, verify_steps
from tests.driver import c23_gate as gate
from tests.driver.discover import Test, directives_of
from tests.driver.kinds import diff_lines
from tests.driver.pp_tokens import spellings


LANES = {f'{profile}-{mode}' for profile in gate.PROFILES for mode in ('cold', 'resident')}
FILES = {'summary.json'} | {f'{lane}/{name}' for lane in LANES
                            for name in ('plan.txt', 'driver.log', 'report.json.gz')}


def member(archive, name, limit):
    entry = archive.getinfo(name)
    require(entry.orig_filename == name and 0 < entry.file_size <= limit
            and entry.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED))
    with archive.open(entry) as stream:
        data = stream.read(limit + 1)
    require(len(data) == entry.file_size)
    return data


def document(raw):
    def invalid(_):
        raise ValueError('non-finite JSON number')
    return json.loads(raw.decode('utf-8'), object_pairs_hook=gate.unique, parse_constant=invalid)


def checkout(repo):
    baseline = gate.parse((repo / gate.BASELINE).read_text())
    expected = inventory(repo)
    require(expected.keys() == baseline.keys())
    cases = {}
    for name, (kind, commands, _) in expected.items():
        path = repo / 'tests' / name
        case = Test(name, path, name.split('/')[0], kind, directives_of(path.read_text()))
        selectors = [word.removeprefix('-fcompat=') for flags in case.directives.get('FLAGS', [])
                     for word in flags.split() if word.startswith('-fcompat=')]
        require((selectors or ['*']) == [baseline[name][0]] and case.one('TIER') != 'nightly')
        cases[name] = case, commands, int(case.one('EXIT', '0')) if kind == 'run' else None
    return baseline, cases


def receipt(meta, revision, profile, resident):
    command = (f'tools/test --no-state --require-oracles --c23-gate --c23-compat {profile} '
               '-j2 --timeout 120 core own/c23 wg14/c23')
    version = VERSION.search(meta['ycxx (c23)'])
    require(version and revision.startswith(version[1]) and meta['revision'] == revision
            and meta['commit'] == revision[:12] and meta['branch'] == 'main' and meta['dirty'] is False
            and meta['target host'] == gate.HOST and meta['compiler under test'] == 'ycxx'
            and meta['command'] == command + (' --daemon' if resident else '')
            and meta['stages'] == 'core' and meta['c23 profile'] == profile
            and meta['c23 requested lifecycle'] == ('private' if resident else 'cold'))
    start, end = meta['c23 start'], meta['c23 end']
    require(start['pid'] == end['pid'])
    for trace in (start, end):
        pid = trace['pid']
        first, second = trace['executed']
        require(type(first) is int and type(second) is int and first >= 0)
        if resident:
            require(re.fullmatch('[1-9][0-9]*', pid) and int(pid) > 1 and trace['root'] == 'reused'
                    and second == 0 and (first > 0 if trace is start else first == 0))
        else:
            require(pid is None and first > 0 and second > 0 and trace['root'] == 'executed')


def check_case(case, commands, expected_exit, row, profile, expectation):
    steps = row['steps']
    code = row['code']
    verify_steps(gate.HOST, case.id, case.kind, commands, expected_exit, code, steps)
    count = len(commands) if commands[-1:] == ('link',) else 1
    if code == 'UNSUPPORTED':
        count = 0
    if code == 'FAIL':
        require(all(re.fullmatch(r'.+ exit [0-9]+ [0-9]+\.[0-9]{2}s', step) for step in steps))
    require(row['c23_invocations'] == [['-fcompat=' + profile]] * count)
    if code == 'PASS':
        require(row['error'] == '')
        if case.kind != 'run':
            command = f'ycxx -E {case.path.name}' if case.kind == 'preprocess' else 'syntax'
            require(len(steps) == 1 and re.fullmatch(
                re.escape(command) + rf' exit {int(case.kind == "reject")} [0-9]+\.[0-9]{{2}}s', steps[0]))
    # The gate inspected the live .i file. Reconstruct the complete recorded
    # diff from the checkout and the one allowed token stream. The diff
    # displays only two context tokens, so check the unchanged tail too.
    if code == 'FAIL' and expectation[1] == 'peers #4061 splice':
        want = spellings('\n'.join(case.directives['PP-EXPECT']), standard='c23')
        actual = spellings('int exposed = 3; int after = 5;', standard='c23')
        require(want == spellings('int after = 5;', standard='c23'))
        prefix, marker, delta = row['output'].partition('[check: -E output: ')
        require(marker and '@@ ' not in prefix and delta == (
            f'{len(want)} token(s) expected, {len(actual)} token(s) reported]\n'
            + diff_lines(want, actual, 'expected', 'ycxx') + '\nFAIL: -E output differs from PP-EXPECT\n'))
        require(case.kind == 'preprocess' and row['stage'] == 'core' and row['standard'] == 'c23'
                and row['kind'] == case.kind and row['error'] == '-E output differs from PP-EXPECT'
                and len(steps) == 1 and steps[0].rsplit(' ', 1)[0] == f'ycxx -E {case.path.name} exit 0')
    else:
        gate.check_row(case, row, profile, expectation)


def lane(archive, name, revision, baseline, cases, summary):
    profile, mode = name.split('-')
    plan = member(archive, name + '/plan.txt', 2 << 20).decode().splitlines()
    require(plan[0] == f'# core: {len(cases)} tests, ~{len(cases)}.0s' and len(plan) == len(cases) + 1)
    require(set(plan[1:]) == {case + '\t1.00s' for case in cases})
    # Auxiliary log only. No outcomes are inferred from its text.
    member(archive, name + '/driver.log', 4 << 20)
    decoder = zlib.decompressobj(16 + zlib.MAX_WBITS)
    data = decoder.decompress(member(archive, name + '/report.json.gz', 2 << 20), 8 << 20)
    require(decoder.eof and not decoder.unused_data and hashlib.sha256(data).hexdigest() == summary['sha256'])
    report = document(data)
    receipt(report['meta'], revision, profile, mode == 'resident')
    rows = report['tests']
    require(isinstance(rows, list) and len(rows) == len(cases))
    gate.validate({key: gate.expected_code(item, profile) for key, item in baseline.items()}, rows)
    for row in rows:
        key = row['name']
        check_case(*cases[key], row, profile, baseline[key])
    counts = Counter(row['code'] for row in rows)
    stages = Counter(row['kind'] + '/' + row['code'] for row in rows)
    differences = sum(row['code'] == 'FAIL' and not baseline[row['name']][1].startswith('all ') for row in rows)
    result = dict(passed=counts['PASS'], failed=counts['FAIL'], excluded=counts['UNSUPPORTED'], total=len(rows))
    require(report['counts'] == dict(counts) and all(type(v) is int for v in report['counts'].values()))
    require(summary == dict(result, executed=len(rows) - result['excluded'], stages=dict(stages),
                            peer_differences_within_failures=differences, sha256=summary['sha256'])
            and all(type(summary[k]) is int for k in summary.keys() - {'stages', 'sha256'})
            and all(type(v) is int for v in summary['stages'].values()))
    return result


def collect_gate(repo, revision, raw_zip_bytes):
    require(re.fullmatch('[0-9a-f]{40}', revision) and len(raw_zip_bytes) <= MAX_ARCHIVE)
    try:
        with zipfile.ZipFile(io.BytesIO(raw_zip_bytes)) as archive:
            require(len(archive.filelist) == len(FILES) and set(archive.namelist()) == FILES)
            summary = document(member(archive, 'summary.json', 64 << 10))
            require(summary['revision'] == revision and summary['lanes'].keys() == LANES)
            baseline, cases = checkout(repo)
            return {name: lane(archive, name, revision, baseline, cases, summary['lanes'][name])
                    for name in sorted(LANES)}
    except (KeyError, IndexError, AttributeError, TypeError, RuntimeError, EOFError,
            zipfile.BadZipFile, zlib.error) as error:
        raise ValueError('invalid C23 gate artifact') from error
