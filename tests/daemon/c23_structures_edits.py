"""Exercise 24 resident edit sequences for #4401 on x86-64 Linux.

    python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_edits.py build/bin/ycxx

Each JSON row includes all attempted stages. Use the M2 trace decoder,
watch protocol and execution checks, with private copies of the M3 inputs.
"""

import json
from pathlib import Path
import re
import shutil
import sys

from c23_procedural_edits import edit, execute, require, trace, watch
from c23_procedural_peers import digest, warmup
from c23_structures import CORPUS, ERRORS, PROFILES, PROGRAMS, TARGET, flags, prepare, variant
from process import Env, failures


def measure(world, row):
    work = world.scope
    name, profile = row['name'], row['profile']
    sources = PROGRAMS[name]
    row['inputs'] = prepare(work, name)
    stages = row['stages'] = {}
    output = work / 'program'
    args = [*flags(profile), *sources, '-o', output.name]
    source = work / sources[-1]
    row['pid'] = warmup(world)

    def build(label, env, expected=0, *, command=args, error_line=None, error_source=source):
        stage = stages[label] = {}
        output.unlink(missing_ok=True)
        rc, out, err = world.cxx(['--trace-engine=json', *command], work, env, timeout=60)
        stage['compile'] = rc
        workers = int(env['YCXX_THREADS']) if label in ('cold1', 'cold4') else None
        try:
            records = [json.loads(line) for line in err.splitlines()]
            trace(records, rc, stage, workers)
            if name == 'mixed':
                summary, = [r['summary'] for r in records if 'summary' in r]
                stage.update(cutoff=summary['cutoff'], recomputed=summary['recomputed'])
                stage['sema'] = {
                    Path(path).name: [e['outcome'] for e in records if e.get('kind') == 'TuSema'
                                      and e.get('key') == Path(path).name]
                    for path in sources
                }
        except (ValueError, KeyError, TypeError):
            stage['tail'] = err[-600:].decode(errors='replace')
            raise
        require(not out, 'unexpected compiler stdout')
        diagnostic = stage['diagnostic']
        if error_line is not None:
            location = re.escape(error_source.name) + rf':{error_line}:\d+: error:'
            require(rc == 1 and not output.exists() and re.search(location, diagnostic)
                    and 'YCXX_UNKNOWN_RESULT' in diagnostic, 'missing located identifier error or stale executable')
            return diagnostic, None
        require(rc == 0, f'{label} compilation failed')
        return diagnostic, execute(output, expected, stage)

    def compare(label, expected=0, **options):
        actual = build(label, world.daemon, expected, **options)
        reference = build(label + '_cold', world.cold, expected, **options)
        require(actual == reference, f'{label} resident result differs from cold')
        return actual

    # Retain separate evidence for failed compiler stages before a workload is supported.
    errors = []
    baseline = {}
    for label, env in [('cold1', dict(world.cold, YCXX_THREADS='1')),
                       ('cold4', dict(world.cold, YCXX_THREADS='4')),
                       ('resident', world.daemon), ('reuse', world.daemon)]:
        try:
            baseline[label] = build(label, env)
        except ERRORS as error:
            stages[label]['error'] = str(error)
            errors.append(label)

    if name == 'mixed':
        # #4065. No file changes while switching language and compatibility profile.
        shutil.copyfile(CORPUS / 'probe.c', work / 'probe.c')
        row['inputs']['probe.c'] = digest(work / 'probe.c')
        other = 'spec' if profile == 'gcc' else 'gcc'
        for label, lang, mode in [('initial', 'c', profile), ('cpp', 'c++', profile),
                                  ('switch', 'c', other), ('restore', 'c', profile)]:
            command = [*flags(mode), '-x', lang, 'probe.c', '-o', output.name]
            expected = 1 if lang == 'c++' else 2 if mode == 'gcc' else 3
            compare('probe_' + label, expected, command=command)
    require(not errors, f'baseline failed {errors}')
    original = baseline['cold1']
    require(all(result == original for result in baseline.values()), 'baseline image or diagnostics differ')
    require(stages['reuse']['root'] == 'reused' and stages['reuse']['executed'] == 0,
            'unchanged resident build failed to reuse its root')

    text = source.read_text()
    prefix, marker, suffix = text.partition('return BONUS;')
    require(marker and marker not in suffix, 'missing or ambiguous return marker')
    edit(source, prefix + 'return YCXX_UNKNOWN_RESULT;' + suffix)
    compare('error', error_line=prefix.count('\n') + 1)
    edit(source, prefix + 'return BONUS + 42;' + suffix)
    compare('repair', 42)
    edit(source, text)
    require(original == build('restore', world.daemon), 'source restoration changed the image or diagnostics')

    if name == 'mixed':
        # #4845. Change only the C callback provider. The null callback
        # path still returns the original seed, but the nonempty fold now
        # fails the consumer's independent weighted-sum check (exit 104).
        provider = work / 'mixed/fold.c'
        body = provider.read_text()
        before, marker, after = body.partition('return seed;')
        require(marker and marker not in after, 'missing or ambiguous provider return')
        edit(provider, before + 'return YCXX_UNKNOWN_RESULT;' + after)
        compare('provider_error', error_line=before.count('\n') + 1, error_source=provider)
        edit(provider, before + 'return seed + count;' + after)
        changed = compare('provider_repair', 104)
        require(changed[1] != original[1], 'provider edit left a stale executable')
        require(changed == build('provider_repeat', world.daemon, 104), 'provider repeat changed the image')
        repeat = stages['provider_repeat']
        require(repeat['root'] == 'reused' and not (repeat['executed'] or repeat['cutoff'] or repeat['recomputed']),
                'provider repair was not reusable')
        edit(provider, body)
        require(original == compare('provider_restore'), 'provider restoration differs from original')
        for label in ('provider_repair', 'provider_restore'):
            sema = stages[label]['sema']
            require('executed' in sema['fold.c'], f'{label} did not analyze the edited provider')
            for sibling in ('summary.c', 'consumer.cpp'):
                outcomes = set(sema[sibling])
                reused = {'verified', 'reused', 'durable'}
                require(outcomes & reused and outcomes <= reused | {'waited'},
                        f'{label} unexpected semantic work for {sibling}: {outcomes}')

        library = work / 'mixed/library.h'
        shared = library.read_text()
        previous = original
        for label, layout, signature in [('layout', True, False), ('signature', True, True)]:
            edit(library, variant(shared, layout, signature))
            current = compare(label)
            require(stages[label]['root'] == 'executed' and current[1] != previous[1],
                    f'{label} edit did not change the native image')
            previous = current
        edit(library, shared)
        require(original == build('abi_restore', world.daemon), 'ABI restoration differs from original')

    # In the mixed case let watch see a live change to both calling
    # conventions. The exit code distinguishes stale output from a rebuild.
    header = library if name == 'mixed' else work / 'config.h'
    config = header.read_text()

    def contents(value):
        if name == 'mixed':
            include = '#include "../config.h"'
            require(config.count(include) == 1, 'missing or ambiguous config include')
            declarations = variant(config, value == 43, value == 43)
            return declarations.replace(include, f'{include}\n#undef BONUS\n#define BONUS {value}')
        require(config.count('#define BONUS 0') == 1, 'missing or ambiguous BONUS definition')
        return config.replace('#define BONUS 0', f'#define BONUS {value}')

    edit(header, contents(43))
    changed = build('header_cold', world.cold, 43)
    edit(header, contents(41))
    reference = compare('instrument', 41)
    watch(world, args, output, header, contents, reference[1], stages)
    for label, expected in [('watch', reference), ('header_edit', changed), ('header_restore', reference)]:
        require((stages[label]['diagnostic'], stages[label]['sha256']) == expected,
                f'{label} differs from cold')
    edit(header, config)
    require(original == build('original', world.daemon), 'original result not restored')
    row['final_pid'] = world.pid()
    require(row['pid'] == row['final_pid'], 'daemon changed during edits')


def matrix(ycxx):
    passed = 0
    for name in PROGRAMS:
        for profile in PROFILES:
            row = dict(name=name, profile=profile, target=TARGET, passed=False)
            try:
                world = Env(ycxx)
                try:
                    measure(world, row)
                finally:
                    world.close()
                row['passed'] = True
                passed += 1
            except ERRORS as error:
                row['error'] = str(error)
            print(json.dumps(row), flush=True)
    return passed == 24 and not failures


if __name__ == '__main__':
    sys.exit(int(not matrix(str(Path(sys.argv[1]).resolve()))))
