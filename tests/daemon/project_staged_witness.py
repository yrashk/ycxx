"""Observe a typed value through a staged artifact executable (#1515)."""

import json
from pathlib import Path
import re
import shlex
import shutil
import stat
import sys
import tempfile

from project_build import action_keys, check_program, check_wire_output_terminal, env_for, run_client, traced_build, tu_outcomes
from project_build_watch import Watch, replace_source
from project_inspection import (
    check_dependency_graph, check_dependency_html, check_location, check_target_dependencies_html,
    check_value_bindings_html, dependency_edge, fact, scope_state,
)
from project_rule_package import check_expansion_views
from project_shader_bundle import check_external_actions, check_native_reused, publication
from project_staged_tool import journal_bytes
from runtime_dir import runtime_root


EXAMPLE = Path(__file__).resolve().parents[2] / 'examples/project-build/staged-witness'
ANALYZER = 'analyzer.sh'
RULE = 'rules/staged_witness.cc'
UNUSED = 'unused.txt'
NATIVE = '.ycxx/out/app'
ARTIFACT = 'artifact("runner", "runner")'
HEADER = 'artifact("config", "header")'
SELECTOR = 'input("analyzer")'
TOOL = 'inputs/artifacts/analyzer/analyzer.sh'
VALUE = 'value("observed", "score")'
EXPORT = 'observed.score'
SCHEMA = 'example.score.v1'


def prepare(scope, journal):
    shutil.copytree(EXAMPLE, scope, ignore=shutil.ignore_patterns('.ycxx'))
    analyzer = scope / ANALYZER
    assert analyzer.stat().st_mode & stat.S_IXUSR, 'fixture analyzer must start executable'
    shebang, script = analyzer.read_text(encoding='utf-8').split('\n', 1)
    analyzer.write_text(f"{shebang}\nprintf '%s\\n' ran >> {shlex.quote(str(journal))}\n{script}", encoding='utf-8')

    rule = scope / RULE
    source = rule.read_text(encoding='utf-8')
    inputs = 'inputs = { script = "analyzer.sh" }'
    assert source.count(inputs) == 1, source
    rule.write_text(source.replace(inputs, 'inputs = { script = "analyzer.sh" unused = "unused.txt" }'),
                    encoding='utf-8')
    (scope / UNUSED).write_text('initial evidence\n', encoding='utf-8')


def score_value(score):
    return f'{SCHEMA}\nscore value={score}'


def inspect(ycxx, scope, env, journal, score=None, *, cold=False):
    before = scope_state(scope)
    recorded = journal_bytes(journal)
    result = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert result.returncode == 0, result.stderr
    plan = json.loads(result.stdout)
    assert plan['schema'] == 1 and plan['target'] == 'app', plan
    if score is None:
        assert plan['dependency_graph']['complete'] is False, plan
        assert any(row['kind'] == 'unresolved' for row in plan['facts']), plan
        assert not any(row['kind'] in {'value-export', 'fact-input'} for row in plan['facts']), plan
        if cold:
            check_dependency_graph(plan, [], complete=False)
            assert not (scope / '.ycxx').exists(), 'cold show created build state'
    else:
        definition = plan['definition']
        tool = fact(plan, 'tool', 'observed', TOOL)
        assert (tool['name'], tool['origin']) == ('tool', SELECTOR), tool
        check_location(tool, definition, 'tools.observe "observed"')
        staged = fact(plan, 'input', 'observed', TOOL.removeprefix('inputs/'))
        assert staged['name'] == 'analyzer' and staged['origin'] == ARTIFACT, staged
        fact(plan, 'schema', 'observed', SCHEMA)
        exported = fact(plan, 'value-export', 'observed', score_value(score))
        consumed = fact(plan, 'fact-input', 'config', score_value(score))
        assert exported['name'] == consumed['name'] == 'score', (exported, consumed)
        assert EXPORT in consumed['origin'], consumed
        assert re.search(r'artifact analyzer receipt [0-9a-f]{32}', exported['origin']), exported
        value_edge = {**dependency_edge(definition, 'config', 'observed', 'facts', VALUE, binding='score'),
                      'export_name': 'score'}
        check_dependency_graph(plan, [
            dependency_edge(definition, 'app', 'config', 'generated_headers', HEADER, output='header'),
            dependency_edge(definition, 'observed', 'runner', 'inputs', 'tools.observe "observed"',
                            binding='analyzer', output='runner'),
        ], value_edges=[value_edge])

        result = run_client(ycxx, scope, env, 'show', 'app', '--format=html')
        assert result.returncode == 0, result.stderr
        assert TOOL in result.stdout, 'missing staged witness tool in HTML'
        check_dependency_html(result.stdout, plan)
        check_target_dependencies_html(result.stdout, plan)
        check_value_bindings_html(result.stdout, plan)
    assert journal_bytes(journal) == recorded and scope_state(scope) == before, 'inspection changed the workspace'
    return plan


def check_observation(events, *, fails=False):
    witness = action_keys(events, 'RuleWitness', 'failed' if fails else 'executed')
    classifier = action_keys(events, 'RuleClassifier')
    assert witness == [EXPORT] and classifier == ([] if fails else [EXPORT]), (witness, classifier)


def check_observation_reuse(events):
    assert not any(event.get('kind') in {'RuleWitness', 'RuleClassifier'} for event in events), events


def value_key(events, score, outcome):
    values = [event for event in events if event.get('kind') == 'RuleValue']
    keys = {event['key'] for event in values if event.get('value') == score_value(score) and event['outcome'] == outcome}
    assert len(keys) == 1, (score, outcome, values)
    return keys.pop()


def replace_analyzer(scope, source, mode):
    pending = scope / '.ycxx' / 'watch-new-analyzer'
    pending.write_text(source, encoding='utf-8')
    pending.chmod(mode)
    pending.replace(scope / ANALYZER)


def check_watch(ycxx, scope, env, journal, initial, stable_key):
    analyzer, executable = scope / ANALYZER, scope / NATIVE
    installed = publication(executable)
    original = analyzer.read_text(encoding='utf-8')
    mode = stat.S_IMODE(analyzer.stat().st_mode)
    watch = Watch(ycxx, scope, env)
    try:
        summary, events, watched = watch.build('unchanged staged witness under watch')
        assert {str(analyzer), str(scope / UNUSED)} <= set(watched), watched
        assert summary['actions_executed'] == 0, summary
        check_external_actions(events)
        check_observation_reuse(events)
        check_native_reused(events, executable, installed)

        replace_source(scope, UNUSED, 'different evidence, same executable bytes and mode\n')
        _, events, _ = watch.build('regenerate an equal analyzer')
        check_external_actions(events, 'runner')
        check_observation_reuse(events)
        check_native_reused(events, executable, installed)
        assert journal_bytes(journal) == b'ran\n', 'equal analyzer receipt relaunched the witness'

        assert original.count("'7'") == 1, original
        spaced = original.replace("'7'", "' 7 '")
        replace_analyzer(scope, spaced, mode)
        _, events, _ = watch.build('new analyzer output with the same typed score')
        check_external_actions(events, 'runner')
        check_observation(events)
        assert value_key(events, 7, 'cutoff') == stable_key
        assert not action_keys(events, 'RuleWorker') and not action_keys(events, 'RuleValueArguments'), events
        check_native_reused(events, executable, installed)
        check_program(executable, 7)
        assert journal_bytes(journal) == b'ran\nran\n'
        equal = inspect(ycxx, scope, env, journal, 7)
        assert equal['dependency_graph'] == initial['dependency_graph']
        assert (fact(equal, 'value-export', 'observed', score_value(7))['origin']
                != fact(initial, 'value-export', 'observed', score_value(7))['origin']), 'show kept stale witness provenance'

        changed = spaced.replace("' 7 '", "' 8 '")
        replace_analyzer(scope, changed, mode)
        _, events, _ = watch.build('change the typed score')
        check_external_actions(events, 'runner', 'config')
        check_observation(events)
        assert value_key(events, 8, 'executed') == stable_key
        assert action_keys(events, 'RuleWorker') == ['config'], events
        assert 'executed' in tu_outcomes(events, 'main.cc') and action_keys(events, 'Link'), events
        check_program(executable, 8)
        published = publication(executable)
        assert published[0] != installed[0], 'typed score edit kept stale native bytes'
        assert journal_bytes(journal) == b'ran\nran\nran\n'
        latest = inspect(ycxx, scope, env, journal, 8)
        assert latest['dependency_graph'] == initial['dependency_graph']

        analyzer.chmod(mode & ~0o111)
        summary, events, watched = watch.build('reject non-executable analyzer bytes', succeeds=False)
        assert str(analyzer) in watched, watched
        assert any('not executable' in item and TOOL in item for item in summary['diagnostics']), summary
        check_external_actions(events, 'runner')
        check_observation(events, fails=True)
        check_native_reused(events, executable, published)
        assert analyzer.read_text(encoding='utf-8') == changed
        assert journal_bytes(journal) == b'ran\nran\nran\n', 'non-executable analyzer was launched'
        check_program(executable, 8)
        inspect(ycxx, scope, env, journal)

        analyzer.chmod(mode)
        summary, events, _ = watch.build('restore the executable analyzer mode')
        assert summary['actions_executed'] == 0, summary
        check_external_actions(events)
        check_observation_reuse(events)
        check_native_reused(events, executable, published)
        assert journal_bytes(journal) == b'ran\nran\nran\n'
        check_program(executable, 8)
        recovered = inspect(ycxx, scope, env, journal, 8)
        assert recovered == latest, 'recovery changed the admitted value plan'
        watch.idle('recovery with an admitted analyzer')
    finally:
        watch.close()


def check_builds(ycxx, scope, env, journal):
    inspect(ycxx, scope, env, journal, cold=True)
    assert not journal.exists(), 'cold inspection launched a witness'
    _, events = traced_build(ycxx, scope, env, 'build the staged witness and app')
    check_external_actions(events, 'runner', 'config')
    check_observation(events)
    stable_key = value_key(events, 7, 'executed')
    assert 'executed' in tu_outcomes(events, 'main.cc') and action_keys(events, 'Link'), events
    assert journal_bytes(journal) == b'ran\n'
    check_program(scope / NATIVE, 7)
    initial = inspect(ycxx, scope, env, journal, 7)
    check_watch(ycxx, scope, env, journal, initial, stable_key)


def check_rejected_witness_definition(ycxx, scope, env, journal):
    rule = scope / RULE
    original = rule.read_text(encoding='utf-8')
    previous = (scope / NATIVE).read_bytes()
    recorded = journal_bytes(journal)
    binding = '    export = "score"\n'
    assert original.count(binding) == 1, original
    rule.write_text(original.replace(binding, 2 * binding), encoding='utf-8')
    try:
        summary, events = traced_build(ycxx, scope, env, 'reject malformed witness definition', succeeds=False)
        [event] = [entry for entry in events if entry.get('kind') == 'ProjectPlan']
        assert event['outcome'] == 'failed' and event['span'] == {
            'file': 'build.ycxx', 'line': 5, 'column': 1, 'end_line': 5, 'end_column': 25,
        }, event
        [report] = summary['diagnostics']
        assert report == event['errors'] and "invalid expansion for 'observed': duplicate field 'export'" in report, report
        assert "rule package 'rules/package'" in report and '<generated rule output>:5:5:' in report, report
        assert 'observed' in action_keys(events, 'RuleWorker') and not action_keys(events, 'RuleWitness'), events
        assert (scope / NATIVE).read_bytes() == previous and journal_bytes(journal) == recorded
    finally:
        rule.write_text(original, encoding='utf-8')


def check_missing_witness_producer_output(ycxx, scope, env, journal):
    rule = scope / RULE
    original = rule.read_text(encoding='utf-8')
    executable = scope / NATIVE
    installed = publication(executable)
    recorded = journal_bytes(journal)
    copy = '    tool = "/bin/cp"\n    args = ["-p", input("script"), output("runner")]'
    skip = '    tool = "/bin/sh"\n    args = ["-c", ":", "runner", input("script"), output("runner")]'
    assert original.count(copy) == 1, original
    replace_source(scope, RULE, original.replace(copy, skip))
    try:
        summary, events = traced_build(ycxx, scope, env, 'generator omits executable required by witness', succeeds=False)
        [origin] = [event for event in events if event.get('kind') == 'ExternalAction' and event.get('error_here')]
        [report] = summary['diagnostics']
        assert origin['key'] == 'runner' and origin['errors'] == report and 'span' not in origin, (summary, origin)
        assert report.startswith('ycxx: error: generator \'runner\' did not produce required output \'runner\' ("analyzer.sh")'), report
        assert 'note: tool "/bin/sh" for build target "app"' in report, report
        assert 'help: make the tool write to "outputs/analyzer.sh" before returning successfully' in report, report
        assert not any(event.get('kind') in {'RuleWitness', 'RuleClassifier'} for event in events), events
        check_wire_output_terminal(ycxx, scope, env, report, has_source=False, generator='runner')
        assert publication(executable) == installed and journal_bytes(journal) == recorded
    finally:
        replace_source(scope, RULE, original)
    _, events = traced_build(ycxx, scope, env, 'repair staged witness producer')
    assert not action_keys(events, 'ExternalAction') and journal_bytes(journal) == recorded, events
    check_program(executable, 8)


def check_unknown_witness_field(ycxx, scope, env, journal):
    rule = scope / RULE
    original = rule.read_text(encoding='utf-8')
    field = '    schema = "example.score.v1"'
    assert original.count(field) == 1, original
    executable = scope / NATIVE
    previous = publication(executable)
    recorded = journal_bytes(journal)
    watch = Watch(ycxx, scope, env)
    try:
        watch.build('successful witness before an emitted field typo')
        replace_source(scope, RULE, original.replace(field, field.replace('schema', 'shcema')))
        summary, events, watched = watch.build('reject observer with an unknown emitted field', succeeds=False)
        [event] = [entry for entry in events if entry.get('kind') == 'ProjectPlan']
        [report] = summary['diagnostics']
        assert report == event['errors'] and event['outcome'] == 'failed', event
        assert event['span'] == {'file': 'build.ycxx', 'line': 5, 'column': 1, 'end_line': 5, 'end_column': 25}, event
        assert "rule package 'rules/package': unknown field 'shcema' for tools.observe" in report, report
        assert ('<generated rule output>:5:5: note: the rule emitted the unknown field here\n'
                '  5 |     shcema = "example.score.v1"\n'
                '    |     ^~~~~~\n') in report, report
        evidence = "while planning the witness for rule 'observed'"
        related = ('<generated rule output>:5:5: note: the rule emitted the unknown field here',
                   '  5 |     shcema = "example.score.v1"',
                   '    |     ^~~~~~')
        assert f'note: {evidence}\n' in report, report
        assert report.endswith("help: change the rule to emit 'schema' instead of 'shcema'\n"), report
        repair = report.splitlines()[-1].removeprefix('help: ')
        assert str(rule) in watched and not action_keys(events, 'RuleWitness'), (watched, events)
        check_expansion_views(ycxx, scope, env, report, "unknown field 'shcema' for tools.observe", evidence, repair,
                              related=(related,), inspect=False, related_caret='^~~~~~')
        assert publication(executable) == previous and journal_bytes(journal) == recorded
        check_program(executable, 8)
        replace_source(scope, RULE, original)
        watch.build('repair the field emitted by the observer')
        check_program(executable, 8)
        watch.idle('observer field repair has settled')
    finally:
        watch.close()
        if rule.read_text(encoding='utf-8') != original:
            replace_source(scope, RULE, original)


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-staged-witness-') as workspace,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        root = Path(workspace).resolve()
        scope, journal = root / 'project', root / 'analyzer-runs'
        env = env_for(runtime)
        prepare(scope, journal)
        try:
            check_builds(ycxx, scope, env, journal)
            check_rejected_witness_definition(ycxx, scope, env, journal)
            check_missing_witness_producer_output(ycxx, scope, env, journal)
            check_unknown_witness_field(ycxx, scope, env, journal)
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
