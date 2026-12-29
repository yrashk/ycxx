"""Compile the same unit in both optimization modes and verify native results."""

import copy
import json
import subprocess
import sys
from pathlib import Path

from process import Env
from system_includes import LINUX, NATIVE_LINUX


SOURCE = '''\
using Word = unsigned long long;
Word high(Word x) { return (x / 9223372036854775808ULL) ^ (x % 9223372036854775808ULL); }
unsigned narrow(unsigned x) { return (x / 2147483648u) ^ (x % 2147483648u); }
unsigned one(unsigned x) { return (x / 1u) ^ (x % 1u); }
long long signed_control(long long x) { return (x / 16LL) ^ (x % 16LL); }
Word non_power(Word x) { return (x / 7ULL) ^ (x % 7ULL); }
Word variable(Word x, Word d) { return (x / d) ^ (x % d); }

int main() {
  Word x = 0;
  for (int i = 0; i < 10000; ++i) {
    if (high(x) != variable(x, 9223372036854775808ULL)) return 1;
    if (narrow(static_cast<unsigned>(x)) != variable(static_cast<unsigned>(x), 2147483648ULL)) return 2;
    if (one(static_cast<unsigned>(x)) != static_cast<unsigned>(x)) return 3;
    if (non_power(x) != variable(x, 7ULL) || signed_control(-79) != 13) return 4;
    x = x * 6364136223846793005ULL + 1442695040888963407ULL;
  }
  return 0;
}
'''

FUSION_SOURCE = '''\
using Word = unsigned long long;
Word quotient(Word x, Word d) { return x / d; }
Word remainder(Word x, Word d) { return x % d; }
Word wide_pair(Word x, Word d) { return ((x / d) << 2) ^ (x % d); }
unsigned narrow_pair(unsigned x, unsigned d) { return (x % d) ^ ((x / d) << 3); }
Word overlapping(Word x, Word d) { return (x % d) + (x / d) * 17 + (x / d) * 3; }
Word different(Word x, Word y, Word d) { return (x / d) ^ (y % d); }
Word forced_loads(volatile Word* x, Word d) { return (*x / d) ^ (*x % d); }
Word changed(Word* x, Word d) {
  Word a = *x / d;
  *x += 1;
  return a ^ (*x % d);
}

int main() {
  Word x = 0;
  for (int i = 0; i < 10000; ++i) {
    Word d = (x >> 41) + 1;
    if (wide_pair(x, d) != ((quotient(x, d) << 2) ^ remainder(x, d))) return 1;
    unsigned y = static_cast<unsigned>(x);
    unsigned e = static_cast<unsigned>(d);
    if (narrow_pair(y, e) != (static_cast<unsigned>(remainder(y, e)) ^
                            (static_cast<unsigned>(quotient(y, e)) << 3))) return 2;
    if (overlapping(x, d) != remainder(x, d) + quotient(x, d) * 20) return 3;
    x = x * 6364136223846793005ULL + 1442695040888963407ULL;
  }
  return 0;
}
'''


def test_tuning(world, shared_components):
    scope = world.scope
    source = scope / 'tuning.cpp'
    fixture = FUSION_SOURCE.replace('int main() {', '''\
Word combined_pair(Word x, Word d) {
  return ((x / d) ^ 0xffffffffULL) + ((x % d) ^ 0x100000000ULL);
}
int main() {''').replace('    unsigned y =', '''\
    if (combined_pair(x, d) != ((quotient(x, d) ^ 0xffffffffULL) +
                                (remainder(x, d) ^ 0x100000000ULL))) return 4;
    unsigned y =''') + '''\
Word branch_pair(Word x, Word d) {
  if (x & 1) return (x / d) ^ (x % d);
  return x;
}
Word split_pair(Word x, Word d) {
  if (x & 1) return x / d;
  return x % d;
}
'''
    source.write_text(fixture)
    path = scope / 'division tuning.ycxx'
    tuning = f'-fycxx-tuning={path.name}'
    heuristic = '-fycxx-optimize=heuristic'

    def compile(env, *args, target=LINUX, link=False, unit=source):
        output = 'tuning-program' if link else 'tuning.o'
        action = '-nostdlib' if link else '-c'
        status, _, trace = world.cxx([target, action, *args, '--trace-engine=json', unit.name, '-o', output],
                                     scope, env, timeout=30)
        assert status == 0, trace.decode(errors='replace')
        return (scope / output).read_bytes(), [json.loads(line) for line in trace.splitlines()]

    def event(rows, kind, key=None):
        return next(row['value'] for row in rows if row.get('kind') == kind and
                    (key is None or row['key'] == key) and row.get('value'))

    def fields(value):
        return dict(field.split('=', 1) for field in value.split() if '=' in field)

    def coverage(rows):
        trace = ''.join(json.dumps(row) + '\n' for row in rows)
        command = [world.ycxx, 'tuning', 'coverage', '--format=json', '-']
        result = subprocess.run(command, input=trace, cwd=scope, check=True, capture_output=True, text=True)
        return json.loads(result.stdout)

    baseline, rows = compile(world.cold, heuristic)
    compiler = fields(event(rows, 'CompilerTuning'))['compiler']
    selected = fields(event(rows, 'Codegen', 'wide_pair'))
    unrelated = fields(event(rows, 'Codegen', 'narrow_pair'))
    quotient = fields(event(rows, 'Codegen', 'quotient'))
    assert 'udiv' in event(rows, 'Lower', 'wide_pair') and event(rows, 'FunctionIr', 'wide_pair')
    assert len(selected['tuning_fingerprint']) == 32
    assert 'tuning_graph=' not in event(rows, 'Codegen', 'main')
    branch = fields(event(rows, 'Codegen', 'branch_pair'))
    combined = fields(event(rows, 'Codegen', 'combined_pair'))
    assert any(block['terminator']['successors'] for block in json.loads(branch['tuning_graph'])['blocks'])

    # #4654, optimization §9.4. AAPCS64 passes this record in one word.
    # Its physical spill and reload surround a typed copy. Keep the function
    # free of symbol operands so Codegen captures an exact tuning graph.
    alias_source = scope / 'alias.cpp'
    alias_source.write_text('''\
extern "C" {
struct Event;
typedef struct Event Item;
struct Event { int lane[2]; };
Item bounce(Item arg) { Item copy = arg; return copy; }
}
''')

    def alias_capture(env):
        obj, events = compile(env, '-O0', '-ffreestanding', target='--target=arm64-apple-darwin',
                              unit=alias_source)
        captured = fields(event(events, 'Codegen', 'bounce'))
        graph = json.loads(captured['tuning_graph'])
        accesses = [node for block in graph['blocks'] for node in block['nodes']
                    if node['op'] in ('load', 'store')]
        tags = [node['attrs']['immediates'][0] for node in accesses]
        assert accesses[0]['op'] == 'store' and accesses[-1]['op'] == 'load', accesses
        assert tags[0] == tags[-1] == '0' * 32, tags
        assert {node['op'] for node in accesses[1:-1]} == {'load', 'store'}, accesses
        assert all(len(tag) == 32 and int(tag, 16) != 0 for tag in tags[1:-1]), tags
        lower = event(events, 'Lower', 'bounce')
        assert lower.count('[byte]') == 2, lower
        return obj, graph, lower

    # Prime the same target with unrelated types. The unit fingerprint
    # is session-local, but exact graph matching uses stable type identities.
    prime = scope / 'prime.cpp'
    prime.write_text('struct Prior { int n; }; int read_prior(Prior p) { return p.n; }')
    compile(world.daemon, '-O0', '-ffreestanding', target='--target=arm64-apple-darwin', unit=prime)
    cold = alias_capture(world.cold)
    resident = alias_capture(world.daemon)
    assert '[T0]' in cold[2] and '[T0]' not in resident[2], (cold[2], resident[2])
    assert cold[:2] == resident[:2], (cold[1:], resident[1:])

    def rule(build, codegen=selected, id='fuse-wide-pair'):
        return {
            'id': id,
            'requires': {'compilerBuild': build, 'targets': ['x86_64-pc-linux-gnu'], 'baseline': 'heuristic'},
            'phase': 'codegen',
            'input': 'ycxx.l2.graph.v1',
            'decision': 'ycxx.x86_64.codegen.divrem.v1',
            'match': {'kind': 'exact-graph', 'graph': json.loads(codegen['tuning_graph'])},
            'action': {'kind': 'select-strategy', 'strategy': 'unsigned-divrem-fusion'},
            'evidence': 'test-comparison.json',
        }

    def profile(*rules):
        return json.dumps({'format': 'ycxx.tuning', 'version': 1, 'rules': rules}, indent=2)

    if shared_components:
        assert compiler == 'unavailable'
        path.write_text(profile(rule('0' * 32)))
        fallback, rows = compile(world.daemon, heuristic, tuning)
        assert fallback == baseline and fields(event(rows, 'CompilerTuning'))['profile'] == 'compiler_unavailable'
        return

    assert len(compiler) == 32
    valid = profile(rule(compiler))
    path.write_text(valid)
    assert compile(world.daemon, heuristic)[0] == baseline
    tuned, rows = compile(world.daemon, heuristic, tuning, '-MD')
    assert 'division\\ tuning.ycxx' in (scope / 'tuning.d').read_text()
    assert fields(event(rows, 'CompilerTuning'))['profile'] == 'loaded'
    assert not any(row.get('kind') in ('FunctionIr', 'Lower') and row['outcome'] == 'executed' for row in rows)
    rendered = fields(event(rows, 'Codegen', 'wide_pair'))
    assert rendered['tuning'] == 'applied' and int(rendered['fused_pairs']) == 1
    assert len(rendered['code_hex']) < len(selected['code_hex'])
    untouched = fields(event(rows, 'Codegen', 'narrow_pair'))
    assert untouched['tuning'] == 'no_match' and untouched['code_hex'] == unrelated['code_hex']
    assert tuned != baseline and compile(dict(world.cold, YCXX_THREADS='4'), heuristic, tuning)[0] == tuned

    if NATIVE_LINUX:
        # PARITY: by design: the profile's ELF machine code runs on x86-64 Linux.
        image, _ = compile(world.daemon, heuristic, tuning, link=True)
        subprocess.run([scope / 'tuning-program'], cwd=scope, check=True, timeout=30)
        assert compile(world.cold, heuristic, tuning, link=True)[0] == image
        assert compile(world.cold, heuristic, link=True)[0] != image
        subprocess.run([scope / 'tuning-program'], cwd=scope, check=True, timeout=30)

    stale = '0' * 32 if compiler != '0' * 32 else '1' * 32
    path.write_text(profile(rule(stale)))
    fallback, rows = compile(world.daemon, heuristic, tuning)
    assert fallback == baseline and fields(event(rows, 'CompilerTuning'))['profile'] == 'stale_compiler'
    stale_coverage = coverage(rows)
    assert stale_coverage['profileStatuses'] == {'stale_compiler': 1} and stale_coverage['decisions'] == 0
    assert compile(world.daemon, heuristic, '-MD')[0] == baseline

    path.write_text(profile(rule(compiler, quotient)))
    fallback, rows = compile(world.daemon, heuristic, tuning)
    assert fallback == baseline and fields(event(rows, 'Codegen', 'quotient'))['tuning'] == 'rejected'

    path.write_text(valid)
    default, rows = compile(world.daemon, heuristic, tuning, '-O0')
    assert default == compile(world.cold, '-O0')[0]
    assert fields(event(rows, 'CompilerTuning'))['profile'] == 'baseline_mismatch'
    other_target = '--target=aarch64-unknown-linux-gnu'
    fallback, rows = compile(world.cold, heuristic, tuning, target=other_target)
    assert fallback == compile(world.cold, heuristic, target=other_target)[0]
    assert fields(event(rows, 'CompilerTuning'))['profile'] == 'target_mismatch'

    # Different content in the captured graph at the same rule ID and path must miss on the warm daemon.
    changed_graph = rule(compiler)
    graph = changed_graph['match']['graph']
    division = next(node for block in graph['blocks'] for node in block['nodes'] if node['op'] == 'urem')
    division['inputs'].reverse()
    path.write_text(profile(changed_graph))
    fallback, rows = compile(world.daemon, heuristic, tuning)
    assert fallback == baseline and fields(event(rows, 'Codegen', 'wide_pair'))['tuning'] == 'no_match'
    path.write_text(valid)
    assert compile(world.daemon, heuristic, tuning)[0] == tuned

    # The names are local wiring references. Object member order and local names may change.
    renamed = rule(compiler)
    graph = renamed['match']['graph']
    names = {}
    for block in graph['blocks']:
        for entry in [*block['args'], *(r for n in [*block['nodes'], block['terminator']] for r in n['results'])]:
            names[entry['id']] = 'renamed-' + entry['id']
            entry['id'] = names[entry['id']]
    for block in graph['blocks']:
        for node in [*block['nodes'], block['terminator']]:
            node['inputs'] = [names[value] for value in node['inputs']]
            for edge in node.get('successors', []):
                edge['args'] = [names[value] for value in edge['args']]
    path.write_text(profile(renamed))
    assert compile(world.daemon, heuristic, tuning)[0] == tuned

    path.write_text(profile(rule(compiler, branch, 'branch-pair')))
    _, rows = compile(world.daemon, heuristic, tuning)
    assert fields(event(rows, 'Codegen', 'branch_pair'))['tuning'] == 'applied'

    second = rule(compiler, unrelated, 'fuse-narrow-pair')
    path.write_text(profile(rule(compiler), second, rule(stale, quotient, 'stale-quotient')))
    both, rows = compile(world.daemon, heuristic, tuning)
    assert both != tuned and fields(event(rows, 'CompilerTuning'))['profile'] == 'partially_loaded'
    assert fields(event(rows, 'Codegen', 'narrow_pair'))['tuning'] == 'applied'
    assert fields(event(rows, 'Codegen', 'wide_pair'))['tuning'] == 'applied'
    load_counts = {item['id']: item['loadStatuses'] for item in coverage(rows)['rules']}
    assert load_counts == {'fuse-narrow-pair': {'eligible': 1}, 'fuse-wide-pair': {'eligible': 1},
                           'stale-quotient': {'stale_compiler': 1}}
    assert compile(world.cold, heuristic, tuning)[0] == both

    competing = rule(compiler, selected, 'competing')
    for env, rules in ((world.daemon, (rule(compiler), competing)), (world.cold, (competing, rule(compiler)))):
        path.write_text(profile(*rules))
        fallback, rows = compile(env, heuristic, tuning)
        conflict = event(rows, 'Codegen', 'wide_pair')
        assert fallback == baseline and fields(conflict)['tuning'] == 'ambiguous'
        assert [line for line in conflict.splitlines() if line.startswith('tuning_rule=')] == [
            'tuning_rule=competing', 'tuning_rule=fuse-wide-pair',
        ]

    def pattern(id, nodes):
        generic = rule(compiler, id=id)
        generic['match'] = {'kind': 'l2-block-pattern', 'nodes': nodes}
        return generic

    division_steps = [{'op': op, 'resultType': 'i64'} for op in ('udiv', 'urem')]
    generic = pattern('fuse-unsigned-64', [{'op': 'load', 'inputs': ['state', None]}] * 2 + division_steps)
    never = pattern('incompatible-operands', [{'op': 'load', 'inputs': ['same', 'same']}] + division_steps)
    path.write_text(profile(rule(compiler), generic, never))
    shown = subprocess.run([world.ycxx, 'tuning', 'show', path.name], cwd=scope, check=True, capture_output=True, text=True)
    assert 'Rule fuse-wide-pair' in shown.stdout and 'exact captured L2 graph' in shown.stdout
    assert 'load($state, _)' in shown.stdout and 'udiv -> i64' in shown.stdout
    normalized = subprocess.run([world.ycxx, 'tuning', 'show', '--format=json', '--rule', generic['id'], path.name],
                                cwd=scope, check=True, capture_output=True, text=True)
    assert json.loads(normalized.stdout)['rules'] == [generic]

    generic_object, rows = compile(world.cold, heuristic, tuning)
    assert generic_object != baseline
    assert fields(event(rows, 'Codegen', 'wide_pair'))['tuning_rule'] == 'fuse-wide-pair'
    assert fields(event(rows, 'Codegen', 'branch_pair'))['tuning_rule'] == generic['id']
    assert fields(event(rows, 'Codegen', 'narrow_pair'))['tuning'] == 'no_match'
    assert fields(event(rows, 'Codegen', 'split_pair'))['tuning'] == 'no_match'

    def decision(name, point='ycxx.x86_64.codegen.divrem.v1'):
        parent = next(row['id'] for row in rows if row.get('kind') == 'Codegen' and row.get('key') == name)
        for record in rows:
            if record.get('kind') != 'TuningDecision' or record.get('parent') != parent:
                continue
            line = next(line for line in record['value'].splitlines() if line.startswith('tuning_result='))
            result = json.loads(line.removeprefix('tuning_result='))
            if result['decision'] == point:
                return result
        raise AssertionError(f'{name} has no {point} decision')

    applied = decision('wide_pair')
    assert applied['outcome'] == 'applied' and applied['reason'] == 'validated' and applied['savedBytes'] > 0
    assert applied['rules'] == ['fuse-wide-pair'] and applied['shadowed'] == [generic['id']]
    assert decision('different')['outcome'] == 'rejected'
    assert decision('narrow_pair')['outcome'] == 'no_match'
    report = coverage(rows)
    totals = {row['id']: row for row in report['rules']}
    assert totals['fuse-wide-pair']['applied'] >= 1 and totals[generic['id']]['applied'] >= 1
    assert totals[generic['id']]['shadowed'] >= 1
    assert not any(totals[never['id']][outcome] for outcome in
                   ('applied', 'rejected', 'ambiguous', 'shadowed', 'budgetExhausted'))
    assert totals[never['id']]['loadStatuses'] == {'eligible': 1}
    assert report['noMatch'] > 0 and report['decisions'] > report['noMatch']
    assert report['profileStatuses'] == {'loaded': 1}
    if NATIVE_LINUX:
        path.write_text(profile(generic))
        compile(world.cold, heuristic, tuning, link=True)
        subprocess.run([scope / 'tuning-program'], cwd=scope, check=True, timeout=30)

    duplicate_pattern = {**generic, 'id': 'competing-pattern'}
    path.write_text(profile(generic, duplicate_pattern))
    fallback, rows = compile(world.cold, heuristic, tuning)
    assert fallback == baseline and decision('wide_pair')['outcome'] == 'ambiguous'
    assert decision('wide_pair')['rules'] == [duplicate_pattern['id'], generic['id']]

    constant_point = 'ycxx.x86_64.codegen.constant-materialization.v1'
    compact = rule(compiler, combined, 'compact-constants')
    compact['decision'] = constant_point
    compact['action']['strategy'] = 'zero-extended-immediate'
    combine = rule(compiler, combined, 'fuse-combined-pair')
    path.write_text(profile(combine, compact))
    composed, rows = compile(world.cold, heuristic, tuning)
    fusion = decision('combined_pair')
    constant = decision('combined_pair', constant_point)
    assert fusion['outcome'] == 'applied' and fusion['fusedPairs'] == 1
    assert constant['outcome'] == 'applied' and constant['shortenedConstants'] == 1
    assert constant['savedBytes'] == 5 and constant['rules'] == [compact['id']]
    code = fields(event(rows, 'Codegen', 'combined_pair'))['code_hex']
    assert (len(combined['code_hex']) - len(code)) // 2 == fusion['savedBytes'] + constant['savedBytes']
    assert compile(world.daemon, heuristic, tuning)[0] == composed
    if NATIVE_LINUX:
        compile(world.daemon, heuristic, tuning, link=True)
        subprocess.run([scope / 'tuning-program'], cwd=scope, check=True, timeout=30)

    path.write_text(profile(combine))
    fusion_only, _ = compile(world.cold, heuristic, tuning)
    path.write_text(profile(combine, compact, {**compact, 'id': 'competing-constants'}))
    fallback, rows = compile(world.cold, heuristic, tuning)
    assert fallback == fusion_only and fallback != composed
    assert decision('combined_pair')['outcome'] == 'applied'
    assert decision('combined_pair', constant_point)['outcome'] == 'ambiguous'

    path.write_text(valid)
    source.write_text(fixture.replace('(x / d) << 2', '(x / d) << 4'))
    fallback, rows = compile(world.cold, heuristic, tuning)
    assert fallback == compile(world.cold, heuristic)[0]
    assert fields(event(rows, 'Codegen', 'wide_pair'))['tuning'] == 'no_match'
    path.write_text(normalized.stdout)
    _, rows = compile(world.cold, heuristic, tuning)
    assert fields(event(rows, 'Codegen', 'wide_pair'))['tuning_rule'] == generic['id']

    broken = copy.deepcopy(rule(compiler))
    broken['match']['graph']['blocks'][0]['terminator']['inputs'] = ['undefined-value']
    bad_type = copy.deepcopy(rule(compiler))
    block = bad_type['match']['graph']['blocks'][0]
    block['terminator']['inputs'][-1] = block['args'][0]['id']
    bad_result = copy.deepcopy(rule(compiler))
    bad_result['match']['graph']['indirectResult'] = 999999
    old_format = (f'ycxx-tuning-v1\ncompiler={compiler}\ntarget=x86_64-pc-linux-gnu\n'
                  f'unit={selected["tuning_fingerprint"]}\nstrategy=unsigned-divrem-fusion\n')
    malformed_profiles = (
        (valid + 'extra', b'trailing characters'),
        (valid.replace('"version": 1', '"version": 1, "version": 1'), b"duplicate member name 'version'"),
        (valid.replace('"version": 1', '"version": 01'), b'invalid JSON number'),
        (profile(rule(compiler), rule(compiler)), b"duplicate tuning rule ID 'fuse-wide-pair'"),
        (profile(broken), b"unknown graph value 'undefined-value'"),
        (profile(bad_type), b'invalid L2 graph'),
        (profile(bad_result), b'the indirect result must name a pointer parameter'),
        (profile(pattern('bad-arity', [{'op': 'udiv', 'inputs': ['x']}])), b'operand count does not match'),
        (profile({**rule(compiler), 'phase': 'l2-optimize'}), b'expected "codegen"'),
        (valid.replace('select-strategy', 'unknown-action'), b'expected "select-strategy"'),
        (valid.replace('unsigned-divrem-fusion', 'zero-extended-immediate'), b'expected "unsigned-divrem-fusion"'),
        (valid.replace('"evidence"', '"evidnce"'), b"unknown member 'evidnce'"),
        (old_format, b'expected a JSON value'),
        (valid.ljust(4 * 1024 * 1024 + 1), b'cannot read tuning profile'),
    )
    for malformed, message in malformed_profiles:
        path.write_text(malformed, encoding='utf-8')
        for env in (world.cold, world.daemon):
            status, _, errors = world.cxx([LINUX, heuristic, tuning, '-c', source.name], scope, env, timeout=30)
            assert status == 1 and message in errors and b'division tuning.ycxx' in errors, (status, errors)
    path.write_text(valid.replace('select-strategy', 'unknown-action'))
    status, _, errors = world.cxx([LINUX, heuristic, tuning, '-c', source.name, '--trace-engine=json'],
                                  scope, world.daemon, timeout=30)
    rows = [json.loads(line) for line in errors.splitlines()]
    diagnostic = next(row for row in rows if row.get('kind') == 'CompilerTuning')
    rendered = diagnostic['errors']
    assert status == 1 and '/rules/0/action/kind' in rendered and 'unknown-action' in rendered
    assert 'tools/tuning-profile' in rendered and 'division tuning.ycxx:' in rendered
    assert diagnostic['span']['file'] == path.name and diagnostic['span']['column'] > 1
    for style in ('-fdiagnostics-color=always', '-fdiagnostics-plain-output'):
        status, _, errors = world.cxx([LINUX, heuristic, tuning, '-c', source.name, style], scope, world.cold,
                                      timeout=30)
        assert status == 1 and b'expected "select-strategy"' in errors
        if style == '-fdiagnostics-color=always':
            assert b'\x1b[' in errors and b'unknown-action' in errors and b'^' in errors
        else:
            assert b'\x1b[' not in errors and b'tools/tuning-profile' not in errors


def test_tuning_targets(world):
    source = world.scope / 'portable-tuning.cpp'
    source.write_text('''\
extern "C" unsigned long long portable(unsigned long long x) {
  return (x / 16ULL) ^ (x % 16ULL);
}
extern "C" unsigned long long other(unsigned long long x) { return x / 7ULL; }
int main() { return portable(0xfedcba987654321fULL) == 0x0fedcba98765432eULL ? 0 : 1; }
''')
    scope = source.parent
    profile = scope / 'portable.json'
    targets = ('x86_64-pc-linux-gnu', 'aarch64-unknown-linux-gnu', 'arm64-apple-darwin')
    decision = 'ycxx.l2.optimize.unsigned-division.v1'
    exporter = Path(__file__).resolve().parents[2] / 'tools/tuning-profile'
    flag = f'-fycxx-tuning={profile.name}'

    def compile(target, env, *flags):
        command = [f'--target={target}', '-O0', '-ffreestanding', '-c', '--trace-engine=json',
                   source.name, '-o', 'portable.o', *flags]
        status, _, trace = world.cxx(command, scope, env, timeout=30)
        assert status == 0, trace.decode(errors='replace')
        return (scope / 'portable.o').read_bytes(), trace

    def results(trace, kind):
        return [row for line in trace.splitlines() if (row := json.loads(line)).get('kind') == kind and row.get('value')]

    def assert_rewritten(trace):
        rewrites = [json.loads(row['value'].split('tuning_result=', 1)[1])
                    for row in results(trace, 'TuningDecision')]
        applied = [rule for rule in rewrites if rule['outcome'] == 'applied']
        assert len(applied) == 1 and applied[0]['phase'] == 'l2-optimize', rewrites
        assert applied[0]['decision'] == decision and applied[0]['rewrittenNodes'] == 2, rewrites

    baselines = {}
    captured = {}
    for target in targets:
        baselines[target], trace = compile(target, world.daemon)
        load_event, = results(trace, 'CompilerTuning')
        assert any(row.get('kind') == 'Build' and row['id'] == load_event['parent']
                   for line in trace.splitlines() if (row := json.loads(line)).get('id'))
        capture = subprocess.run([sys.executable, exporter, '-', '--function', 'portable', '--decision', decision],
                                 input=trace, check=True, capture_output=True)
        captured[target] = json.loads(capture.stdout)
        profile.write_bytes(capture.stdout)
        assert_rewritten(compile(target, world.daemon, flag)[1])

    shared = captured[targets[0]]
    rule = shared['rules'][0]
    rule['requires']['targets'] = [*targets, 'wasm32-unknown-unknown', 'riscv64-unknown-linux-gnu']
    rule['match'] = {'kind': 'l2-block-pattern', 'nodes': [{'op': 'udiv', 'resultType': 'i64'},
                                                         {'op': 'urem', 'resultType': 'i64'}]}
    native_only = copy.deepcopy(rule)
    native_only.update(id='intel-fusion', phase='codegen', decision='ycxx.x86_64.codegen.divrem.v1',
                       action={'kind': 'select-strategy', 'strategy': 'unsigned-divrem-fusion'})
    native_only['requires'].update(targets=[targets[0]], baseline='heuristic')
    shared['rules'].append(native_only)
    profile.write_text(json.dumps(shared))
    cold_traces = []
    for target in targets:
        tuned, trace = compile(target, world.cold, flag)
        cold_traces.append(trace)
        assert tuned != baselines[target]
        assert_rewritten(trace)
        result = subprocess.run([world.ycxx, 'tuning', 'coverage', '--format=json', '-'],
                                input=trace, check=True, capture_output=True)
        loads = {entry['id']: entry['loadStatuses'] for entry in json.loads(result.stdout)['rules']}
        expected = 'baseline_mismatch' if target == targets[0] else 'target_mismatch'
        assert loads == {rule['id']: {'eligible': 1}, 'intel-fusion': {expected: 1}}
        assert compile(target, world.daemon, flag)[0] == tuned
    combined = subprocess.run([world.ycxx, 'tuning', 'coverage', '--format=json', '-'],
                              input=b''.join(cold_traces), check=True, capture_output=True)
    per_rule = {entry['id']: entry for entry in json.loads(combined.stdout)['rules']}
    shared_counts = per_rule[rule['id']]
    assert shared_counts['applied'] == len(targets)
    for target in targets:
        assert shared_counts['byTarget'][target]['applied'] == 1
        assert shared_counts['byTarget'][target]['loadStatuses'] == {'eligible': 1}
        expected = 'baseline_mismatch' if target == targets[0] else 'target_mismatch'
        assert per_rule['intel-fusion']['byTarget'][target]['loadStatuses'] == {expected: 1}

    if NATIVE_LINUX:
        status, _, stderr = world.cxx([LINUX, '-O0', '-nostdlib', flag, source.name, '-o', 'portable-program'],
                                     scope, world.daemon, timeout=30)
        assert status == 0, stderr.decode(errors='replace')
        subprocess.run([scope / 'portable-program'], cwd=scope, check=True, timeout=30)

    # A known strategy can be listed alongside future hardware and skip unsupported
    # implementations on the currently selected backend.
    rule['phase'] = 'codegen'
    rule['decision'] = 'ycxx.x86_64.codegen.divrem.v1'
    rule['requires']['baseline'] = 'heuristic'
    rule['action'] = {'kind': 'select-strategy', 'strategy': 'unsigned-divrem-fusion'}
    shared['rules'] = [rule]
    profile.write_text(json.dumps(shared))
    untuned, trace = compile(targets[1], world.cold, flag, '-fycxx-optimize=heuristic')
    event, = results(trace, 'CompilerTuning')
    assert 'profile=unsupported_target' in event['value']
    assert untuned == compile(targets[1], world.cold, '-fycxx-optimize=heuristic')[0]


def main(ycxx, shared_components=False):
    world = Env(ycxx)
    scope = world.scope
    optimizer = '-fycxx-optimize=heuristic'

    def compile(env, *args):
        status, _, stderr = world.cxx([LINUX, *args], scope, env, timeout=30)
        assert status == 0, (args, stderr.decode(errors='replace'))
        return stderr

    def object_bytes(env, *args):
        compile(env, *args, '-c', 'input.cpp', '-o', 'input.o')
        return (scope / 'input.o').read_bytes()

    try:
        (scope / 'input.cpp').write_text(SOURCE)
        baseline = object_bytes(world.daemon, '-O0')
        assert object_bytes(world.daemon) == baseline
        trace = compile(world.daemon, optimizer, '--trace-engine=json', '-c', 'input.cpp', '-o', 'input.o')
        optimized = (scope / 'input.o').read_bytes()
        assert baseline != optimized
        assert object_bytes(world.daemon, optimizer, '-O0') == baseline
        events = [json.loads(line) for line in trace.splitlines()]
        models = [row['value'] for row in events if row.get('kind') == 'DivisionModel' and row['outcome'] == 'executed']
        assert models.count('model=unsigned_power_of_two_division candidates=2') == 3, models
        assert models.count('model=unsigned_power_of_two_division candidates=0') == 4, models
        decisions = [row['value'].splitlines()[0] for row in events
                     if row.get('kind') == 'Optimized' and row['outcome'] == 'executed']
        assert decisions.count('path=heuristic candidates=2 applied=2 validation=passed') == 3, decisions
        assert decisions.count('path=baseline fallback=no_candidates') == 4, decisions
        for workers in ('1', '4'):
            assert object_bytes(dict(world.cold, YCXX_THREADS=workers), optimizer) == optimized

        # PARITY: by design: the ELF object comparison runs everywhere, execution needs Linux x86-64.
        if NATIVE_LINUX:
            images = []
            for mode in ('-O0', optimizer):
                compile(world.daemon, mode, '-nostdlib', 'input.cpp', '-o', 'program')
                subprocess.run([scope / 'program'], cwd=scope, check=True, timeout=30)
                images.append((scope / 'program').read_bytes())
            assert images[0] != images[1]

        (scope / 'fusion.cpp').write_text(FUSION_SOURCE)
        solver = '-fycxx-optimize=solver'
        compile(world.daemon, optimizer, '-c', 'fusion.cpp', '-o', 'fusion.o')
        comparison = (scope / 'fusion.o').read_bytes()
        trace = compile(world.daemon, solver, '--trace-engine=json', '-c', 'fusion.cpp', '-o', 'fusion.o')
        solved = (scope / 'fusion.o').read_bytes()
        assert solved != comparison
        events = [json.loads(line) for line in trace.splitlines()]
        solves = [row for row in events if row.get('kind') == 'DivisionFusionSolve' and row['outcome'] == 'executed']
        assert len(solves) == 3, solves
        assert all(row['worker'] == row['end_worker'] and 'backend=exact_prefix budget=4096' in row['value'] and
                   'outcome=optimal pairs=1' in row['value'] for row in solves), solves
        validations = [row for row in events if row.get('kind') == 'DivisionFusionValidate' and
                       row['outcome'] == 'executed']
        assert len(validations) == 3 and all('validation=passed' in row['value'] for row in validations), validations
        decisions = [row['value'] for row in events if row.get('kind') == 'Optimized' and
                     row['outcome'] == 'executed' and row['value'].startswith('path=solver ')]
        assert len(decisions) == 3 and all('validation=passed' in row for row in decisions), decisions
        for workers in ('1', '4'):
            cold = dict(world.cold, YCXX_THREADS=workers)
            compile(cold, solver, '-c', 'fusion.cpp', '-o', 'fusion.o')
            assert (scope / 'fusion.o').read_bytes() == solved
        if NATIVE_LINUX:
            for mode in (optimizer, solver):
                compile(world.daemon, mode, '-nostdlib', 'fusion.cpp', '-o', 'program')
                subprocess.run([scope / 'program'], cwd=scope, check=True, timeout=30)
        test_tuning(world, shared_components)
        if not shared_components:
            test_tuning_targets(world)
    finally:
        world.close()


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:] == ['1'])
