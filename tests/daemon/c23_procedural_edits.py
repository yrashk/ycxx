"""Check procedural C edits, trace, watch and worker determinism (#4082).

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural_edits.py build/bin/ycxx

One JSON line per workload and profile. All 33 rows must pass. The baseline
uses the complete original sources. All instrumentation is in private copies.
"""

import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import signal
import subprocess
import sys
import time

from c23_procedural import CORPUS, PROGRAMS, TARGET
from process import Env, failures


def require(condition, message):
    if not condition:
        raise ValueError(message)


def edit(path, text):
    temporary = path.with_suffix('.tmp')
    temporary.write_text(text)
    temporary.replace(path)


def execute(output, expected, stage):
    stage['sha256'] = hashlib.sha256(output.read_bytes()).hexdigest()
    run = subprocess.run([output], cwd=output.parent, capture_output=True, timeout=5)
    stage.update(exit=run.returncode, expected=expected)
    require(run.returncode == expected and not run.stdout and not run.stderr,
            f'unexpected execution result {run.returncode}, {run.stdout!r}, {run.stderr!r}')
    return stage['sha256']


# docs/TRACE.md. The JSON writer emits every outcome, including zeros.
OUTCOMES = ('executed', 'cutoff', 'verified', 'reused', 'durable', 'input',
            'recomputed', 'waited', 'failed', 'stopped')


def trace(records, rc, stage, workers=None):
    require(all(isinstance(r, dict) and 'error' not in r for r in records), 'invalid trace record')
    end, = [r for r in records if 'exit_status' in r]
    summary, = [r['summary'] for r in records if 'summary' in r]
    require(isinstance(summary, dict), 'invalid engine trace summary')
    root, = [r for r in records if r.get('kind') == 'Build' and r['parent'] == 0]
    # A reused root alone cannot rule out an executed dependency. Count
    # the events independently before trusting an edit or reuse result.
    counts = dict.fromkeys(OUTCOMES, 0)
    for event in records:
        if 'id' not in event:
            require('outcome' not in event, 'engine trace outcome without event id')
            continue
        require(type(event['id']) is int, 'invalid engine trace event id')
        outcome = event.get('outcome')
        require(outcome in OUTCOMES, 'unknown engine trace outcome')
        counts[outcome] += 1
    counts['events'] = sum(counts.values())
    require('id' in root and end['exit_status'] == rc, 'inconsistent engine trace')
    for key, count in counts.items():
        require(type(summary.get(key)) is int and summary[key] == count,
                f'inconsistent engine trace count for {key}')
    stage.update(compile=end['exit_status'], root=root['outcome'], diagnostic=end['diagnostics'],
                 executed=summary['executed'], reused=summary['reused'], events=summary['events'])
    require('ignoring YCXX_THREADS' not in end['diagnostics'], 'worker count was not honored')
    if workers is not None:
        # In docs/TRACE.md, -1 is the requesting thread, outside the pool.
        ids = {r[key] for r in records if 'id' in r for key in ('worker', 'end_worker')}
        stage['workers'] = sorted(ids)
        require(summary['executed'] > 0 and ids and all(-1 <= i < workers for i in ids),
                'cold trace has no execution or an out-of-range worker')
    return summary


def watch(world, args, output, header, contents, reference, stages):
    """Consume complete trace rounds, bounding both waits and the pending log."""
    output.unlink(missing_ok=True)
    client = subprocess.Popen([world.ycxx, 'cxx', '--watch', '--trace-engine=json', *args], cwd=world.scope,
                              env=world.daemon, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    world.clients.append(client)
    try:
        with selectors.DefaultSelector() as selector:
            selector.register(client.stderr, selectors.EVENT_READ)
            pending = b''
            rounds = [('watch', 41), ('header_edit', 43), ('header_restore', 41)]
            for number, (label, expected) in enumerate(rounds, start=1):
                stage = stages[label] = {}
                if number > 1:
                    edit(header, contents(expected))
                deadline = time.monotonic() + 45
                records = []
                size = len(pending)
                while True:
                    remaining = deadline - time.monotonic()
                    require(remaining > 0, 'watch timed out')
                    line, separator, tail = pending.partition(b'\n')
                    if not separator:
                        require(selector.select(remaining), 'watch timed out')
                        data = os.read(client.stderr.fileno(), 65536)
                        size += len(data)
                        require(data and size <= 16 * 1024 * 1024, 'watch stopped or trace too large')
                        pending += data
                        continue
                    pending = tail
                    record = json.loads(line)
                    require(isinstance(record, dict), 'invalid watch record')
                    if 'watching' in record:
                        paths = record['watching']
                        require(isinstance(paths, list) and str(header.resolve()) in paths,
                                f'watch omitted {header.name}')
                        break
                    records.append(record)
                stage['build'], = [r['build'] for r in records if 'build' in r]
                require(stage['build'] == number, 'unexpected watch build number')
                trace(records, 0, stage)
                if number == 2:
                    require(stage['root'] == 'executed', 'changed header did not execute Build')
                digest = execute(output, expected, stage)
                require((digest == reference) == (expected == 41), 'wrong watched executable digest')
    finally:
        alive = client.poll() is None
        if alive:
            client.send_signal(signal.SIGINT)
        try:
            status = client.wait(timeout=10)
        except subprocess.TimeoutExpired:
            client.kill()
            client.wait(timeout=5)
            raise
        finally:
            client.stderr.close()
    require(alive and status == -signal.SIGINT, f'unexpected watch exit {status}')


def measure(world, row):
    name = row['name']
    sources = PROGRAMS[name]
    mixed = name == 'mixed'
    required = sources + (['mixed/range.h'] if mixed else [])
    missing = [path for path in required if not (CORPUS / path).is_file()]
    if missing:
        row['missing'] = missing
        return
    work = world.scope
    for path in required:
        (work / path).parent.mkdir(exist_ok=True)
        shutil.copyfile(CORPUS / path, work / path)
    row['inputs'] = {path: hashlib.sha256((work / path).read_bytes()).hexdigest() for path in required}
    source = work / sources[-1]
    header = source.with_name('range.h' if mixed else 'edit.h')
    original = source.read_text()
    shared = header.read_text() if mixed else ''
    output = work / 'prog'
    args = [f'--target={TARGET}', '-nostdinc', '-fcompat=' + row['profile'], *sources, '-o', output.name]
    stages = row['stages'] = {}

    def build(label, env, expected=0, error_line=None):
        stage = stages[label] = {}
        output.unlink(missing_ok=True)
        rc, stdout, stderr = world.cxx(['--trace-engine=json', *args], work, env, timeout=60)
        stage['compile'] = rc
        try:
            workers = int(env['YCXX_THREADS']) if label in ('cold1', 'cold4') else None
            trace([json.loads(line) for line in stderr.splitlines()], rc, stage, workers)
        except (ValueError, KeyError, TypeError):
            stage['tail'] = stderr[-600:].decode(errors='replace')
            raise
        require(not stdout, 'unexpected compiler stdout')
        if error_line is not None:
            location = re.escape(source.name) + rf':{error_line}:\d+: error:'
            require(rc == 1 and not output.exists() and re.search(location, stage['diagnostic']) and
                    'YCXX_UNKNOWN_RESULT' in stage['diagnostic'], 'expected a located identifier error and no executable')
            return
        require(rc == 0, 'compilation failed')
        return execute(output, expected, stage)

    # Keep both worker counts and both resident attempts visible even when
    # the unmodified workload does not yet compile.
    errors = []
    for label, env in [('cold1', dict(world.cold, YCXX_THREADS='1')),
                       ('cold4', dict(world.cold, YCXX_THREADS='4')),
                       ('resident', world.daemon), ('reuse', world.daemon)]:
        try:
            build(label, env)
            if label == 'resident':
                row['pid'] = world.pid()
        except (OSError, subprocess.TimeoutExpired, ValueError, KeyError, TypeError) as error:
            errors.append(label)
            stages[label]['error'] = str(error)
    require(not errors, f'baseline failed {errors}')
    require(row['pid'] and stages['reuse']['root'] == 'reused' and stages['reuse']['executed'] == 0,
            'expected a warm resident build')
    baseline = stages['cold1']['sha256']
    require(all(s['sha256'] == baseline and s['diagnostic'] == stages['cold1']['diagnostic']
                for s in stages.values()), 'baseline image or diagnostics differ')

    # N3096 §§6.10.2, 6.10.4, 6.8.6.4. Keep all workload checks. Change
    # only main's successful return. For mixed sources rename both external
    # functions via their shared header so stale C objects cannot link.
    def contents(value):
        names = ''.join(f'#define range_{kind} range_{kind}_{value}\n' for kind in ('minimum', 'maximum'))
        return f'#define YCXX_EDIT_RESULT {value}\n' + (names if mixed else '') + shared

    prefix, marker, suffix = original.rpartition('return 0;')
    require(marker and suffix.strip() == '}' and 'int main(' in prefix, 'missing final success return')
    if not mixed:
        prefix = '#include "edit.h"\n' + prefix

    def change(expression):
        edit(source, prefix + f'return {expression};' + suffix)

    edit(header, contents(41))
    change('YCXX_EDIT_RESULT')
    reference = build('instrument', world.daemon, 41)
    change('YCXX_UNKNOWN_RESULT')
    error_line = prefix.count('\n') + 1
    build('error', world.daemon, error_line=error_line)
    build('error_cold', world.cold, error_line=error_line)
    require(stages['error']['diagnostic'] == stages['error_cold']['diagnostic'],
            'resident error diagnostic differs from cold')
    change('YCXX_EDIT_RESULT + 1')
    repaired = build('repair', world.daemon, 42)
    require(repaired == build('repair_cold', world.cold, 42), 'repaired image differs from cold')
    change('YCXX_EDIT_RESULT')
    require(reference == build('restore', world.daemon, 41), 'source restoration changed the image')
    watch(world, args, output, header, contents, reference, stages)
    edit(source, original)
    if mixed:
        edit(header, shared)
    else:
        header.unlink()
    require(baseline == build('original', world.daemon), 'unmodified image not restored')
    row['final_pid'] = world.pid()
    require(row['pid'] == row['final_pid'], 'daemon changed during edits')
    row['passed'] = True


def matrix(ycxx):
    passed = 0
    for name in PROGRAMS:
        for profile in ('spec', 'gcc', 'clang'):
            row = dict(name=name, profile=profile, target=TARGET, passed=False)
            try:
                world = Env(ycxx)
                try:
                    measure(world, row)
                finally:
                    world.close()
            except (OSError, subprocess.TimeoutExpired, ValueError, KeyError, TypeError) as error:
                row.update(passed=False, error=str(error))
            print(json.dumps(row), flush=True)
            passed += row['passed']
    return len(PROGRAMS) == 11 and passed == 33 and not failures


if __name__ == '__main__':
    sys.exit(int(not matrix(str(Path(sys.argv[1]).resolve()))))
