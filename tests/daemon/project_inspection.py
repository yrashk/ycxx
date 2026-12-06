"""Inspect source, resolved provenance, build diffs, and target navigation including the graph (#1604)."""

from collections import Counter, defaultdict
import html
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from project_build import daemon_identity, env_for, run_client, traced_build
from runtime_dir import runtime_root


MARKUP = '<script>alert("definition")</script> & report'
UNSAFE_SOURCE = 'src/literal <b>&".cc'
UNSAFE_TARGET = 'group/<script data-catalog-probe="1">&\tleaf</script>'
CORE = 'core <b data-dependency-probe="1">&'
INSPECTION_TARGETS = [
    ('app', 'cpp.executable'), (CORE, 'cpp.library'), ('wire', 'generate'), ('wire_schema', 'generate'),
]


def prepare(scope):
    for directory in ('src', 'auto', 'include', 'fallback'):
        (scope / directory).mkdir()
    (scope / 'src/main.cc').write_text('int main() { return 0; }\n', encoding='utf-8')
    for index, source in enumerate((UNSAFE_SOURCE, 'src/core.cc', 'auto/first.cc')):
        (scope / source).write_text(f'int fixture_{index}() {{ return {index}; }}\n', encoding='utf-8')

    generator = scope / 'generator.sh'
    generator.write_text(r'''#!/bin/sh
printf ran > "$1" || exit 5
printf 'int generated_wire() { return 0; }\n' > "$3" || exit 5
printf '\n' > "$4"
''', encoding='utf-8')
    generator.chmod(0o700)
    (scope / 'schema.txt').write_text('schema\n', encoding='utf-8')

    # Keep the CRLF on the original comment and omit the final newline.
    return f'''# {MARKUP}\r
generate "wire_schema" {{
    tool = "/bin/cp"
    args = [input("file"), output("schema")]
    inputs = {{ file = "schema.txt" }}
    outputs = {{ schema = "schema.txt" }}
}}
generate "wire" {{
    tool = {json.dumps(str(generator))}
    args = [{json.dumps(str(scope / 'generator-ran'))}, input("schema"), output("source"), output("header")]
    inputs = {{ schema = artifact("wire_schema", "schema") }}
    outputs = {{ source = "wire.cc" header = "wire.h" }}
}}
cpp.library {json.dumps(CORE)} {{
    sources = ["src/core.cc"]
    public_include_dirs = ["include", "fallback"]
}}
cpp.executable "app" {{
    sources = ["src/main.cc", {json.dumps(UNSAFE_SOURCE)}, glob("auto/*.cc"), artifact("wire", "source")]
    generated_headers = [artifact("wire", "header")]
    deps = [{json.dumps(CORE)}]
}}'''


def show(ycxx, scope, *args):
    result = subprocess.run([ycxx, 'show', 'app', *args], cwd=scope, capture_output=True, timeout=20)
    assert result.returncode == 0, (args, result.returncode, result.stderr.decode('utf-8', errors='replace'))
    return result.stdout


def show_json(ycxx, scope, *args):
    obj = json.loads(show(ycxx, scope, '--format=json', *args))
    assert obj['schema'] == 1 and obj['target'] == 'app', obj
    return obj


def fact(snapshot, kind, target, value):
    found = [item for item in snapshot['facts']
             if (item['kind'], item['target'], item['value']) == (kind, target, value)]
    assert len(found) == 1, (kind, target, value, found)
    item = found[0]
    assert item['name'] and item['origin'], item
    assert type(item['line']) is int and type(item['column']) is int, item
    assert item['line'] > 0 and item['column'] > 0, item
    return item


def manifest_location(definition, start):
    line = definition.count('\n', 0, start) + 1
    previous = definition.rfind('\n', 0, start)
    column = len(definition[previous + 1:start].encode('utf-8')) + 1
    return {'path': 'build.ycxx', 'line': line, 'column': column}


def check_location(item, definition, spelling):
    location = manifest_location(definition, definition.index(spelling))
    assert (item['line'], item['column']) == (location['line'], location['column']), (spelling, location, item)


def dependency_edge(definition, consumer, producer, usage, spelling, *, start=0, output=None, binding=None):
    edge = {'consumer': consumer, 'producer': producer, 'usage': usage,
            'location': manifest_location(definition, definition.index(spelling, start))}
    if output is not None:
        edge['output'] = output
    if binding is not None:
        edge['binding'] = binding
    return edge


def check_dependency_graph(plan, edges, *, complete=True, value_edges=()):
    def order(edge):
        location = edge['location']
        return (edge['consumer'], location['line'], location['column'], edge['usage'], edge['producer'],
                edge.get('output', edge.get('export_name', '')), edge.get('binding', ''))

    assert 'dependency_graph' in plan, 'selected plan omitted the dependency graph'
    expected = {'complete': complete, 'edges': sorted(edges, key=order),
                'value_edges': sorted(value_edges, key=order)}
    assert plan['dependency_graph'] == expected, (plan['dependency_graph'], expected)
    assert plan['dependency_graph']['complete'] is complete, plan['dependency_graph']


def check_dependency_html(document, plan):
    # Module discovery also imports the plan fact checks here.
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    section = parsed.section('dependencies', 'Dependencies')
    facts = parsed.section('facts', 'Plan facts')
    assert parsed.elements.index(section) < parsed.elements.index(facts)
    graph = plan['dependency_graph']
    incomplete = 'Incomplete plan. Showing resolved dependencies so far.'
    assert (incomplete in section.visible()) == (not graph['complete']), section.visible()
    if not graph['edges']:
        message = 'No dependencies.' if graph['complete'] else 'No resolved dependencies yet.'
        assert message in section.visible(), section.visible()
        return

    table, = (node for node in section.descendants if node.tag == 'table')
    assert [node.visible().strip() for node in table.descendants if node.tag == 'th'] == [
        'Consumer', 'Usage', 'Producer', 'Declared at',
    ]
    rows = [[node for node in row.descendants if node.tag == 'td']
            for row in table.descendants if row.tag == 'tr']
    rows = [row for row in rows if row]
    assert len(rows) == len(graph['edges']), rows
    manifest = parsed.section('manifest', 'build.ycxx')
    anchors = {node.attrs.get('id'): node for node in manifest.descendants}
    lines = plan['definition'].splitlines()
    for row, edge in zip(rows, graph['edges']):
        consumer, usage, producer, declared = row
        for cell, field, label, optional in (
            (consumer, 'consumer', None, None),
            (usage, 'usage', 'Binding', 'binding'),
            (producer, 'producer', 'Output', 'output'),
        ):
            wanted = [edge[field]]
            if optional in edge:
                wanted.append(edge[optional])
                assert label in cell.visible(), (edge, cell.visible())
            assert [node.visible() for node in cell.descendants if node.tag == 'code'] == wanted, (
                edge, cell.visible())
        line, column = edge['location']['line'], edge['location']['column']
        link, = (node for node in declared.descendants if node.tag == 'a')
        identifier = f'manifest-line-{line}'
        assert link.attrs['href'] == f'#{identifier}' and link.visible() == f'build.ycxx:{line}:{column}', edge
        assert anchors[identifier].visible() == lines[line - 1], edge
    assert not any(node.attrs.get('data-dependency-probe') == '1' for node in parsed.elements)


def check_value_bindings_html(document, plan):
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    dependencies = parsed.section('dependencies', 'Dependencies')
    section = parsed.section('value-bindings', 'Value bindings')
    facts = parsed.section('facts', 'Plan facts')
    assert parsed.elements.index(dependencies) < parsed.elements.index(section) < parsed.elements.index(facts)
    graph = plan['dependency_graph']
    incomplete = 'Incomplete plan. Showing resolved value bindings so far.'
    assert (incomplete in section.visible()) == (not graph['complete']), section.visible()
    edges = graph['value_edges']
    if not edges:
        message = 'No value bindings.' if graph['complete'] else 'No resolved value bindings yet.'
        assert message in section.visible(), section.visible()
        return

    table, = (node for node in section.descendants if node.tag == 'table')
    assert [node.visible().strip() for node in table.descendants if node.tag == 'th'] == [
        'Consumer', 'Usage', 'Producer', 'Declared at',
    ]
    rows = [[node for node in row.descendants if node.tag == 'td']
            for row in table.descendants if row.tag == 'tr']
    rows = [row for row in rows if row]
    assert len(rows) == len(edges), rows
    manifest = parsed.section('manifest', 'build.ycxx')
    anchors = {node.attrs.get('id'): node for node in manifest.descendants}
    lines = plan['definition'].splitlines()
    for edge, (consumer, usage, producer, declared) in zip(edges, rows):
        for cell, expected in ((consumer, [edge['consumer']]), (usage, [edge['usage'], edge['binding']]),
                               (producer, [edge['producer'], edge['export_name']])):
            assert [node.visible() for node in cell.descendants if node.tag == 'code'] == expected, edge
        assert 'Binding' in usage.visible() and 'Export' in producer.visible(), edge
        site = edge['location']
        line, column = site['line'], site['column']
        link, = (node for node in declared.descendants if node.tag == 'a')
        identifier = f'manifest-line-{line}'
        assert link.attrs['href'] == f'#{identifier}' and link.visible() == f'build.ycxx:{line}:{column}', edge
        assert anchors[identifier].visible() == lines[line - 1], edge
    assert not any(node.attrs.get('data-value-probe') == '1' for node in parsed.elements)


def graph_target_ids(plan):
    graph = plan['dependency_graph']
    names = {plan['target']}
    for edge in graph['edges'] + graph['value_edges']:
        names.update((edge['consumer'], edge['producer']))
    ordered = sorted(names, key=lambda name: name.encode('utf-8'))
    return {name: f'plan-target-{index}' for index, name in enumerate(ordered)}


def check_target_dependencies_html(document, plan):
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    navigation = parsed.section('target-dependencies', 'Target dependencies')
    dependencies = parsed.section('dependencies', 'Dependencies')
    assert parsed.elements.index(navigation) < parsed.elements.index(dependencies)
    graph = plan['dependency_graph']
    incomplete = 'Incomplete plan. Showing resolved target dependencies so far.'
    assert (incomplete in navigation.visible()) == (not graph['complete']), navigation.visible()

    outgoing = defaultdict(list)
    for edge in graph['edges'] + graph['value_edges']:
        outgoing[edge['consumer']].append(edge)
    ids = graph_target_ids(plan)
    selected = plan['target']
    order = [selected, *(name for name in ids if name != selected)]
    cards = [node for node in navigation.descendants if node.tag == 'article']
    assert [card.attrs.get('id') for card in cards] == [ids[name] for name in order]
    document_ids = (node.attrs.get('id', '') for node in parsed.elements)
    assert Counter(value for value in document_ids if value.startswith('plan-target-')) == Counter(ids.values())

    manifest = parsed.section('manifest', 'build.ycxx')
    anchors = {node.attrs.get('id'): node for node in manifest.descendants}
    lines = plan['definition'].splitlines()
    for name, card in zip(order, cards):
        heading, = (node for node in card.descendants if node.tag == 'h3')
        assert [node.visible() for node in heading.descendants if node.tag == 'code'] == [name], name
        rows = [node for node in card.descendants if node.tag == 'li']
        edges = outgoing[name]
        assert len(rows) == len(edges), name
        if not edges:
            empty = 'No resolved inputs.' if graph['complete'] else 'No resolved inputs yet.'
            assert empty in card.visible(), (name, card.visible())
        found, expected = Counter(), Counter()
        for row in rows:
            producer, location = (node for node in row.descendants if node.tag == 'a')
            name_code, = (node for node in producer.descendants if node.tag == 'code')
            usage, = (node for node in row.descendants if node.tag == 'code' and node.parent is row)
            details = []
            for node in row.descendants:
                if node.tag == 'span' and node.attrs.get('class') == 'origin':
                    value, = (item for item in node.descendants if item.tag == 'code')
                    details.append((node.visible().split()[0], value.visible()))
            found[producer.attrs['href'], name_code.visible(), usage.visible(), tuple(sorted(details)),
                  location.attrs['href'], location.visible()] += 1
        for edge in edges:
            details = tuple(sorted((label, edge[key]) for label, key in (
                ('Binding', 'binding'), ('Output', 'output'), ('Export', 'export_name'),
            ) if key in edge))
            producer = edge['producer']
            path, line, column = (edge['location'][key] for key in ('path', 'line', 'column'))
            anchor = f'manifest-line-{line}'
            assert anchors[anchor].visible() == lines[line - 1], edge
            expected[f'#{ids[producer]}', producer, edge['usage'], details,
                     f'#{anchor}', f'{path}:{line}:{column}'] += 1
        assert found == expected, (name, found, expected)
    for attribute in ('data-dependency-probe', 'data-value-probe', 'data-value-binding-probe'):
        assert not any(attribute in node.attrs for node in navigation.descendants), attribute


def check_target_graph_html(document, plan):
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    graph = parsed.section('target-graph-heading', 'Graph')
    assert graph.attrs.get('id') == 'target-graph' and 'hidden' in graph.attrs, graph.attrs
    assert ('Incomplete plan' in graph.visible()) == (not plan['dependency_graph']['complete']), graph.visible()

    def by_id(identifier, elements):
        matches = [node for node in elements if node.attrs.get('id') == identifier]
        assert len(matches) == 1, (identifier, len(matches))
        return matches[0]

    for name in ('reset', 'expand-inputs', 'expand-consumers'):
        button = by_id(f'graph-{name}', graph.descendants)
        assert button.tag == 'button' and button.visible().strip(), button.attrs
    heading = by_id('graph-target', graph.descendants)
    assert heading.tag.startswith('h'), heading.tag
    viewport = by_id('graph-viewport', graph.descendants)
    assert viewport.attrs.get('role') == 'region' and viewport.attrs.get('tabindex') == '0', viewport.attrs
    stage = by_id('graph-stage', viewport.descendants)
    edges = by_id('graph-edges', stage.descendants)
    assert edges.tag == 'canvas' and edges.attrs.get('aria-hidden') == 'true', edges.attrs
    nodes = by_id('graph-nodes', stage.descendants)
    assert not nodes.descendants and not nodes.visible().strip(), 'graph emitted a second target tree'
    assert by_id('graph-count', graph.descendants).attrs.get('role') == 'status'
    by_id('graph-details', graph.descendants)

    navigation = parsed.section('target-dependencies', 'Target dependencies')
    fallback = navigation
    while fallback is not None:
        assert 'hidden' not in fallback.attrs, 'target cards are unavailable before the graph initializes'
        fallback = fallback.parent
    # The existing card links carry each resolved artifact and value occurrence.
    references = [node for node in parsed.elements if node.tag == 'a'
                  and node.attrs.get('href', '').startswith('#plan-target-')]
    dependencies = plan['dependency_graph']
    assert len(references) == len(dependencies['edges']) + len(dependencies['value_edges']), references
    assert all(node in navigation.descendants for node in references)

    facts = parsed.section('facts', 'Plan facts')
    manifest = parsed.section('manifest', 'build.ycxx')
    anchors = {node.attrs.get('id'): node for node in manifest.descendants}
    lines = plan['definition'].splitlines()
    kinds = {'source', 'include', 'rule', 'output', 'host-target', 'native-target', 'link-input'}
    ids = graph_target_ids(plan)
    wanted = Counter((ids[row['target']], row['kind'], row['value'].replace('\x7f', r'\x7F'),
                      row['line'], row['column']) for row in plan['facts']
                     if row['kind'] in kinds and row['target'] in ids)
    found = Counter()
    for row in parsed.elements:
        if not {'data-graph-target', 'data-graph-kind'} & row.attrs.keys():
            continue
        assert row.tag == 'tr' and row in facts.descendants, row.attrs
        target, kind = row.attrs['data-graph-target'], row.attrs['data-graph-kind']
        value, = (node for node in row.descendants if node.attrs.get('class') == 'fact-value')
        links = [node for node in row.descendants if node.tag == 'a']
        if links:
            link, = links
            _, line, column = link.visible().split(':')
            line, column = int(line), int(column)
            assert link.attrs['href'] == f'#manifest-line-{line}', link.attrs
            line_text = lines[line - 1].replace('\x7f', r'\x7F')
            assert anchors[f'manifest-line-{line}'].visible() == line_text
        else:
            line = column = 0
        found[target, kind, value.visible(), line, column] += 1
    assert found == wanted, (found, wanted)

    scripts = [node for node in parsed.elements if node.tag == 'script']
    assert len(scripts) == 1 and 'src' not in scripts[0].attrs and scripts[0].visible().strip(), (
        'expected one inline graph script')
    assert all(attribute not in node.attrs for node in parsed.elements
               for attribute in ('data-dependency-probe', 'data-catalog-probe', 'data-saved-dependency-probe'))
    assert all(value not in scripts[0].visible() for value in (CORE, MARKUP, UNSAFE_SOURCE, UNSAFE_TARGET))
    return scripts[0].visible()


def check_dependency_changes_html(document, definition, changes, *, value_bindings=False):
    # Module discovery also imports the plan fact checks here.
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    if value_bindings:
        identifier, heading, label = 'value-binding-changes', 'Value binding changes', 'Value binding'
        detail = 'export_name'
    else:
        identifier, heading, label = 'dependency-changes', 'Dependency changes', 'Dependency'
        detail = 'output'
    if changes is None:
        assert not parsed.sections(identifier), ('show compared unavailable dependency graphs', identifier)
        return
    section = parsed.section(identifier, heading)
    if value_bindings:
        artifacts = parsed.section('dependency-changes', 'Dependency changes')
        current = parsed.section('dependencies', 'Dependencies')
        assert parsed.elements.index(artifacts) < parsed.elements.index(section) < parsed.elements.index(current)
    if not changes:
        assert f'No {heading.lower()}.' in section.visible(), section.visible()
        return

    table, = (node for node in section.descendants if node.tag == 'table')
    assert [node.visible().strip() for node in table.descendants if node.tag == 'th'] == [
        label, 'Before', 'After',
    ]
    rows = [[node for node in row.descendants if node.tag == 'td']
            for row in table.descendants if row.tag == 'tr']
    rows = [row for row in rows if row]
    assert len(rows) == len(changes), rows
    source = parsed.section('manifest', 'build.ycxx')
    anchors = {node.attrs.get('id'): node for node in source.descendants}
    lines = definition.splitlines()
    for row, group in zip(rows, changes):
        identity, before, after = row
        edge = (group['after'] or group['before'])[0]
        fields = ('consumer', 'producer', 'usage', 'binding', detail)
        assert [node.visible() for node in identity.descendants if node.tag == 'code'] == [
            edge[key] for key in fields if key in edge
        ], (edge, identity.visible())
        if value_bindings:
            assert 'Binding' in identity.visible() and 'Export' in identity.visible(), edge
        for side, cell in (('before', before), ('after', after)):
            locations = [edge['location'] for edge in group[side]]
            count = len(locations)
            noun = 'occurrence' if count == 1 else 'occurrences'
            assert cell.visible().strip().startswith(f'{count} {noun}'), (group, cell.visible())
            sites = [f"{site['path']}:{site['line']}:{site['column']}" for site in locations]
            assert [node.visible().strip() for node in cell.descendants if node.tag == 'li'] == sites, group
            links = [(node.attrs['href'], node.visible()) for node in cell.descendants if node.tag == 'a']
            expected = []
            if side == 'after':
                for site, text in zip(locations, sites):
                    line = site['line']
                    anchor = f'manifest-line-{line}'
                    expected.append((f'#{anchor}', text))
                    assert anchors[anchor].visible() == lines[line - 1], site
            assert links == expected, (group, links)
    assert not any(node.attrs.get('data-dependency-probe') == '1' for node in parsed.elements)
    assert not any(node.attrs.get('data-saved-dependency-probe') == '1' for node in parsed.elements)
    assert not any(node.attrs.get('data-value-binding-probe') == '1' for node in parsed.elements)


def scope_state(scope):
    state = {}
    for path in scope.rglob('*'):
        stat = path.lstat()
        state[path.relative_to(scope)] = stat.st_ino, stat.st_size, stat.st_mtime_ns, stat.st_mode
    return state


def compare_dependencies(ycxx, scope, snapshot, current, expected):
    before = scope_state(scope)
    args = ('--against', snapshot.name)
    encoded = show(ycxx, scope, '--format=json', *args)
    assert show(ycxx, scope, '--format=json', *args) == encoded, 'dependency comparison changed between reads'
    diff = json.loads(encoded)
    assert diff['schema'] == 1 and diff['target'] == 'app', diff
    if expected is None:
        assert 'dependency_changes' not in diff, diff
    else:
        assert diff.get('dependency_changes') == expected, (diff.get('dependency_changes'), expected)
    document = show(ycxx, scope, '--format=html', *args).decode('utf-8')
    check_dependency_changes_html(document, current['definition'], expected)
    check_dependency_html(document, current)
    check_target_dependencies_html(document, current)
    check_target_graph_html(document, current)
    assert scope_state(scope) == before, 'dependency comparison changed the workspace'
    return diff


def compare_value_bindings(ycxx, scope, env, snapshot, current, expected):
    before = scope_state(scope)
    args = ('--against', str(snapshot))

    def compare(format_):
        result = run_client(ycxx, scope, env, 'show', 'app', f'--format={format_}', *args)
        assert result.returncode == 0, result.stderr
        return result.stdout

    encoded = compare('json')
    assert compare('json') == encoded, 'value binding comparison changed between reads'
    diff = json.loads(encoded)
    assert diff['schema'] == 1 and diff['target'] == 'app', diff
    if expected is None:
        assert 'value_binding_changes' not in diff, diff
    else:
        assert diff.get('value_binding_changes') == expected, (diff.get('value_binding_changes'), expected)
    document = compare('html')
    check_dependency_changes_html(document, current['definition'], expected, value_bindings=True)
    check_value_bindings_html(document, current)
    check_target_dependencies_html(document, current)
    check_target_graph_html(document, current)
    assert scope_state(scope) == before, 'value binding comparison changed the workspace'
    return diff


def check_catalog_html(document, definition, targets):
    # Module discovery also imports the plan fact checks below.
    from project_module_graph import PlanHTML

    parsed = PlanHTML(document)
    assert any(node.tag in ('h1', 'h2') and node.visible().strip() == 'Workspace targets'
               for node in parsed.elements), document
    manifest = parsed.section('manifest', 'build.ycxx')
    if not targets:
        assert 'No target declarations.' in html.unescape(document), document
        return
    table, = (node for node in parsed.elements if node.tag == 'table')
    assert [node.visible().strip() for node in table.descendants if node.tag == 'th'] == [
        'Target', 'Rule', 'Declared at',
    ]
    rows = [[node for node in row.descendants if node.tag == 'td']
            for row in table.descendants if row.tag == 'tr']
    rows = [row for row in rows if row]
    assert len(rows) == len(targets), rows
    anchors = {node.attrs.get('id'): node for node in manifest.descendants}
    lines = definition.splitlines()
    for row, target in zip(rows, targets):
        line, column = target['location']['line'], target['location']['column']
        location = f'build.ycxx:{line}:{column}'
        assert [cell.visible().strip() for cell in row] == [target['name'], target['kind'], location], target
        link, = (node for node in row[-1].descendants if node.tag == 'a')
        assert link.attrs['href'] == f'#manifest-line-{line}' and link.visible().strip() == location, target
        assert anchors[f'manifest-line-{line}'].visible() == lines[line - 1], target
    assert not any(node.attrs.get('data-catalog-probe') == '1' for node in parsed.elements)


def check_catalog(ycxx, scope, env, definition, declarations, *, warm=False):
    before = scope_state(scope)
    daemon = daemon_identity(ycxx, scope, env)
    assert (daemon is not None) == warm, daemon

    def catalog(*args):
        result = run_client(ycxx, scope, env, 'show', '--targets', *args)
        assert result.returncode == 0 and not result.stderr, (args, result)
        return result.stdout

    obj = json.loads(catalog('--format=json'))
    assert obj.keys() == {'schema', 'targets'} and obj['schema'] == 1, obj
    targets = obj['targets']
    assert [(target['name'], target['kind']) for target in targets] == declarations, targets
    for target in targets:
        assert target.keys() == {'name', 'kind', 'location'}, target
        location = target['location']
        assert location.keys() == {'path', 'line', 'column'} and location['path'] == 'build.ycxx', location
        spelling = f"{target['kind']} {json.dumps(target['name'], ensure_ascii=False)}"
        check_location(location, definition, spelling)

    text = catalog()
    assert catalog('--format=text') == text
    heading, *rows = text.splitlines()
    assert heading == 'Workspace targets', text
    if targets:
        assert len(rows) == len(targets), text
        decoder = json.JSONDecoder()
        for row, target in zip(rows, targets):
            location = target['location']
            site = f"{location['path']}:{location['line']}:{location['column']}"
            row = row.strip()
            name, end = decoder.raw_decode(row)
            assert name == target['name'] and row[end:].split() == [target['kind'], site], row
    else:
        assert [row.strip() for row in rows] == ['No target declarations.'], text

    check_catalog_html(catalog('--format=html'), definition, targets)
    assert scope_state(scope) == before, 'catalog changed the workspace or build state'
    assert daemon_identity(ycxx, scope, env) == daemon, 'catalog changed the resident daemon'
    return obj


def check_catalog_options(ycxx, scope, env):
    before = scope_state(scope)
    for args in (
        ('--targets', 'app'), ('app', '--targets'),
        ('--targets', '--target', 'x86_64-pc-linux-gnu'),
        ('--target=x86_64-pc-linux-gnu', '--targets'),
        ('--targets', '--against', 'unused.json'),
        ('--format=source', '--targets'),
        ('--targets', '--format=source', '--format=html'),
        ('--targets', '--format=json', '--format=source'),
        ('--targets', '--targets'),
    ):
        result = run_client(ycxx, scope, env, 'show', *args)
        assert result.returncode == 2 and result.stderr and not result.stdout, (args, result)
    assert scope_state(scope) == before, 'invalid catalog flags changed the workspace'


def check_catalog_scopes(ycxx, scope, env):
    scope.mkdir()
    child = scope / 'child'
    recipe = scope / 'rules'
    vacant = scope / 'empty'
    broken = scope / 'broken'
    missing = scope / 'missing'
    for directory in (child, recipe, vacant, broken, missing):
        directory.mkdir()

    parent = f'''# {MARKUP}\r
use plugin("rules/package") as media
    media.cook {json.dumps(UNSAFE_TARGET)} {{}}
cpp.executable "leaf" {{ sources = ["main.cc"] }}
  cpp.library "é-last" {{ sources = ["other.cc"] }}
cpp.library "Z-first" {{ sources = ["other.cc"] }}
  cpp.library "group/leaf" {{ sources = ["other.cc"] }}'''
    current = '   generate "leaf" {}\ncpp.library "child-only" {}\n'
    empty = '# A plugin import is not a declared target.\nuse plugin("absent/package") as ghost\n'
    (scope / 'build.ycxx').write_bytes(parent.encode('utf-8'))
    (child / 'build.ycxx').write_text(current, encoding='utf-8')
    (vacant / 'build.ycxx').write_text(empty, encoding='utf-8')
    (broken / 'build.ycxx').write_text('cpp.library "dupe" {}\ncpp.executable "dupe" {}\n', encoding='utf-8')

    script = 'printf ran > "$1"; exit 7'
    (recipe / 'build.ycxx').write_text(f'''host_action "package" {{
    tool = "/bin/sh"
    args = ["-c", {json.dumps(script)}, "recipe", {json.dumps(str(scope / 'recipe-ran'))}, output("plugin")]
    outputs = {{ plugin = "rules.so" }}
}}
''', encoding='utf-8')

    before = scope_state(scope)
    check_catalog(ycxx, scope, env, parent, [
        ('Z-first', 'cpp.library'), (UNSAFE_TARGET, 'media.cook'), ('group/leaf', 'cpp.library'),
        ('leaf', 'cpp.executable'), ('é-last', 'cpp.library'),
    ])
    check_catalog(ycxx, child, env, current, [('child-only', 'cpp.library'), ('leaf', 'generate')])
    check_catalog(ycxx, vacant, env, empty, [])
    for directory in (broken, missing):
        result = run_client(ycxx, directory, env, 'show', '--targets', '--format=json')
        assert result.returncode == 1 and 'build.ycxx' in result.stderr and not result.stdout, result
        if directory == broken:
            assert 'duplicate target' in result.stderr, result
    assert scope_state(scope) == before, 'catalog touched a nested workspace or package recipe'


def check_catalog_rejection(ycxx, scope, env, diagnostic, *, format_='json', line=None):
    before = scope_state(scope)
    runtime = Path(env['YCXX_RUNTIME_DIR'])
    runtime_before = scope_state(runtime)
    try:
        result = subprocess.run([ycxx, 'show', '--targets', f'--format={format_}'],
                                cwd=scope, env=env, capture_output=True, timeout=20)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f'catalog blocked reading {scope / "build.ycxx"}') from error
    assert result.returncode == 1 and not result.stdout, result
    stderr = result.stderr.decode('utf-8')
    location = 'build.ycxx' if line is None else f'build.ycxx:{line}:'
    assert diagnostic in stderr and location in stderr, stderr
    assert scope_state(scope) == before and scope_state(runtime) == runtime_before, 'rejected catalog wrote state'


def check_catalog_manifest_paths(ycxx, scope, env):
    for name in ('fifo', 'linked-fifo', 'directory', 'linked-file'):
        (scope / name).mkdir(parents=True)
    fifo = scope / 'fifo' / 'build.ycxx'
    os.mkfifo(fifo, 0o600)
    (scope / 'linked-fifo' / 'build.ycxx').symlink_to(fifo)
    (scope / 'directory' / 'build.ycxx').mkdir()
    for name in ('fifo', 'linked-fifo', 'directory'):
        check_catalog_rejection(ycxx, scope / name, env, 'not a regular file')

    linked = scope / 'linked-file'
    definition = 'cpp.library "é" {}\n  cpp.library "库/🚀" {}\n'
    (linked / 'definition.ycxx').write_text(definition, encoding='utf-8')
    (linked / 'build.ycxx').symlink_to('definition.ycxx')
    check_catalog(ycxx, linked, env, definition, [('é', 'cpp.library'), ('库/🚀', 'cpp.library')])


def check_catalog_manifest_encoding(ycxx, scope, env):
    scope.mkdir(parents=True)
    manifest = scope / 'build.ycxx'
    for definition, line in (
        (b'# target names\ncpp.library "caf\xe9" {}\n', 2),
        (b'# bad comment \xe9\ncpp.library "valid" {}\n', 1),
        (b'cpp.library "overlong \xc0\xaf" {}\n', 1),
        (b'cpp.library "surrogate \xed\xa0\x80" {}\n', 1),
        (b'cpp.library "out of range \xf4\x90\x80\x80" {}\n', 1),
    ):
        manifest.write_bytes(definition)
        for format_ in ('json', 'text', 'html'):
            check_catalog_rejection(ycxx, scope, env, 'invalid UTF-8', format_=format_, line=line)


def check_manifest_diagnostics(ycxx, scope, env):
    scope.mkdir()
    (scope / 'main.cc').write_text('int main() { return 0; }\n', encoding='utf-8')
    manifest = scope / 'build.ycxx'
    # The manifest parser treats a lone CR as whitespace. The displayed line still advances.
    malformed = 'cpp.executable "app" {\r    sources ["main.cc"]\r\n}\n'
    manifest.write_bytes(malformed.encode('utf-8'))
    before = scope_state(scope)
    text = run_client(ycxx, scope, env, 'show', 'app')
    assert text.returncode == 1 and not text.stdout, text
    assert 'build.ycxx:2:13: error: expected \'=\' after field "sources"' in text.stderr, text.stderr
    assert '  2 |     sources ["main.cc"]\n    |             ^' in text.stderr, text.stderr
    for target in ('app', '--targets'):
        result = run_client(ycxx, scope, env, 'show', target, '--format=json')
        assert result.returncode == 1 and not result.stdout, result
        assert json.loads(result.stderr) == {'error': text.stderr}, result
    raw = subprocess.run([ycxx, 'show', 'app', '--format=source'], cwd=scope, env=env,
                         capture_output=True, timeout=20)
    assert raw.returncode == 0 and raw.stdout == malformed.encode('utf-8') and not raw.stderr, raw
    assert scope_state(scope) == before, 'inspection or its help modified the workspace'

    match = re.search(r"help: insert '([^']*)' at build\.ycxx:(\d+):(\d+)", text.stderr)
    assert match, text.stderr
    insertion, line, column = match.groups()
    lines = malformed.splitlines(keepends=True)
    offset = sum(len(part) for part in lines[:int(line) - 1]) + int(column) - 1
    manifest.write_bytes((malformed[:offset] + insertion + malformed[offset:]).encode('utf-8'))
    for target in ('app', '--targets'):
        repaired = run_client(ycxx, scope, env, 'show', target, '--format=json')
        assert repaired.returncode == 0 and json.loads(repaired.stdout) and not repaired.stderr, repaired

    missing_target = run_client(ycxx, scope, env, 'show', 'absent', '--format=json')
    assert missing_target.returncode == 1 and 'unknown target \'absent\'' in json.loads(missing_target.stderr)['error']
    raw_target = subprocess.run([os.fsencode(ycxx), b'show', b'bad-\xff', b'--format=json'], cwd=scope, env=env,
                                capture_output=True, timeout=20)
    assert raw_target.returncode == 1 and not raw_target.stdout, raw_target
    assert r"unknown target 'bad-\xff'" in json.loads(raw_target.stderr)['error'], raw_target.stderr
    snapshot = scope / 'bad-snapshot.json'
    snapshot.write_text('{broken', encoding='utf-8')
    comparison = run_client(ycxx, scope, env, 'show', 'app', '--against', snapshot.name, '--format=json')
    assert comparison.returncode == 1 and snapshot.name in json.loads(comparison.stderr)['error'], comparison

    manifest.write_text('cpp.executable "app" { sources }\n', encoding='utf-8')
    no_value = run_client(ycxx, scope, env, 'show', 'app', '--format=json')
    assert no_value.returncode == 1, no_value
    error = json.loads(no_value.stderr)['error']
    assert 'expected \'=\' after field "sources"' in error and 'help: insert' not in error, error


def check_unresolved(ycxx, scope, definition):
    assert show(ycxx, scope, '--format=source') == definition.encode('utf-8')
    plan = show_json(ycxx, scope)
    assert plan['definition'] == definition, plan
    unresolved = fact(plan, 'unresolved', 'app', 'standard/rules')
    assert unresolved['name'] == 'cpp.executable', unresolved
    check_location(unresolved, definition, 'cpp.executable "app"')
    assert not any(item['kind'] == 'source' for item in plan['facts']), plan
    check_dependency_graph(plan, [], complete=False)
    document = show(ycxx, scope, '--format=html').decode('utf-8')
    check_dependency_html(document, plan)
    check_value_bindings_html(document, plan)
    check_target_dependencies_html(document, plan)
    script = check_target_graph_html(document, plan)
    assert not (scope / '.ycxx').exists(), 'cold inspection created build state'
    assert not (scope / 'generator-ran').exists(), 'cold inspection ran the generator'
    return script


def check_views(ycxx, scope, definition, graph_script):
    before = scope_state(scope)
    assert show(ycxx, scope, '--format=source') == definition.encode('utf-8')
    snapshot = show_json(ycxx, scope)
    assert show_json(ycxx, scope) == snapshot, 'same plan produced different inspection output'
    assert snapshot['definition'] == definition, snapshot
    assert not any(item['kind'] == 'unresolved' for item in snapshot['facts']), snapshot

    literal = fact(snapshot, 'source', 'app', 'src/main.cc')
    check_location(literal, definition, '"src/main.cc"')
    expanded = fact(snapshot, 'source', 'app', 'auto/first.cc')
    assert 'glob("auto/*.cc")' in expanded['origin'], expanded
    check_location(expanded, definition, 'glob("auto/*.cc")')
    generated = fact(snapshot, 'source', 'app', '.ycxx/virtual/wire/wire.cc')
    assert 'wire' in generated['origin'] and 'source' in generated['origin'], generated
    check_location(generated, definition, 'artifact("wire", "source")')
    inherited = fact(snapshot, 'include', 'app', 'include')
    assert 'core' in inherited['origin'], inherited
    check_location(inherited, definition, '"include"')
    assert fact(snapshot, 'output', 'wire', '.ycxx/virtual/wire/wire.h')['name'] == 'header'
    fact(snapshot, 'tool', 'wire', 'generator.sh')
    fact(snapshot, 'input', 'wire', 'artifacts/schema/schema.txt')
    check_dependency_graph(snapshot, [
        dependency_edge(definition, 'app', 'wire', 'sources', 'artifact("wire", "source")', output='source'),
        dependency_edge(definition, 'app', 'wire', 'generated_headers', 'artifact("wire", "header")', output='header'),
        dependency_edge(definition, 'app', CORE, 'deps', json.dumps(CORE), start=definition.index('deps = [')),
        dependency_edge(definition, 'wire', 'wire_schema', 'inputs', 'artifact("wire_schema", "schema")',
                        output='schema', binding='schema'),
    ])

    text = show(ycxx, scope).decode('utf-8')
    assert show(ycxx, scope, '--format=text') == text.encode('utf-8')
    assert all(fragment in text for fragment in ('auto/first.cc', 'src/main.cc', 'wire.cc', 'core')), text

    encoded = show(ycxx, scope, '--format=html')
    assert show(ycxx, scope, '--format=html') == encoded, 'same plan produced different HTML'
    document = encoded.decode('utf-8')
    visible = html.unescape(document)
    assert all(fragment in visible for fragment in (MARKUP, UNSAFE_SOURCE, 'auto/first.cc', 'src/main.cc')), document
    assert MARKUP not in document and UNSAFE_SOURCE not in document, 'inspection HTML contains unescaped user text'
    assert '&lt;script&gt;' in document and '&lt;b&gt;&amp;' in document, 'inspection HTML did not escape markup'
    check_dependency_html(document, snapshot)
    check_value_bindings_html(document, snapshot)
    check_target_dependencies_html(document, snapshot)
    assert check_target_graph_html(document, snapshot) == graph_script, 'graph script depends on author data'
    assert scope_state(scope) == before, 'inspection changed files or build state'

    assert not (scope / 'generator-ran').exists(), 'inspection ran the generator'
    assert not (scope / '.ycxx' / 'out').exists(), 'inspection published build output'
    return snapshot


def check_dependency_identities(ycxx, scope, current):
    graph = current['dependency_graph']
    library, = (edge for edge in graph['edges'] if edge['usage'] == 'deps')
    bound, = (edge for edge in graph['edges'] if edge['usage'] == 'inputs')
    escaped_site = {'path': '<b data-saved-dependency-probe="1">&.ycxx', 'line': 50, 'column': 9}
    repeated_library = {**library, 'location': escaped_site}
    retired_output = {**bound, 'output': 'retired-schema'}
    retired_binding = {**bound, 'binding': 'retired-binding'}
    saved = {**graph, 'edges': [*graph['edges'], retired_binding, retired_output, repeated_library]}
    snapshot = scope / 'saved-dependencies.json'
    snapshot.write_text(json.dumps({**current, 'dependency_graph': saved}), encoding='utf-8')

    changes = [
        {'before': [repeated_library, library], 'after': [library]},
        {'before': [retired_output], 'after': []},
        {'before': [retired_binding], 'after': []},
    ]
    diff = compare_dependencies(ycxx, scope, snapshot, current, changes)
    assert diff['changes'] == [], diff
    if 'module_graph' in current:
        assert 'module_changes' in diff, diff

    # A partial saved graph cannot establish that any occurrence is absent.
    snapshot.write_text(json.dumps({**current, 'dependency_graph': {**saved, 'complete': False}}), encoding='utf-8')
    assert compare_dependencies(ycxx, scope, snapshot, current, None)['changes'] == []


def check_diff(ycxx, scope, definition, snapshot):
    before = scope / 'before.json'
    earlier_schema_1 = {key: value for key, value in snapshot.items() if key != 'dependency_graph'}
    before.write_text(json.dumps(earlier_schema_1), encoding='utf-8')
    (scope / 'auto' / 'new.cc').write_text('', encoding='utf-8')
    after = show_json(ycxx, scope)
    assert after['definition'] == snapshot['definition'] == definition, 'the glob changed without a manifest edit'

    diff = compare_dependencies(ycxx, scope, before, after, None)
    new_source = fact(after, 'source', 'app', 'auto/new.cc')
    changes = diff['changes']
    assert len(changes) == 1 and changes[0]['change'] == 'added', diff
    assert changes[0]['after'] == new_source and changes[0].get('before') is None, diff
    check_dependency_identities(ycxx, scope, after)

    baseline = scope / 'after.json'
    baseline.write_text(json.dumps(after), encoding='utf-8')
    manifest = scope / 'build.ycxx'
    shifted = '# shift all origin locations\n\n' + definition
    manifest.write_bytes(shifted.encode('utf-8'))
    moved = show_json(ycxx, scope)
    assert fact(moved, 'source', 'app', 'auto/new.cc')['line'] == new_source['line'] + 2
    moved_diff = compare_dependencies(ycxx, scope, baseline, moved, [])
    assert moved_diff['changes'] == [], 'provenance alone changed the plan'

    (scope / 'auto' / 'new.cc').unlink()
    removed = show_json(ycxx, scope, '--against', baseline.name)['changes']
    assert len(removed) == 1 and removed[0]['change'] == 'removed', removed
    assert removed[0]['before'] == new_source and removed[0].get('after') is None, removed


def main():
    ycxx = Path(sys.argv[1]).resolve()
    with (
        tempfile.TemporaryDirectory(prefix='ycxx-inspection-') as directory,
        tempfile.TemporaryDirectory(prefix='yb', dir=runtime_root('yb')) as runtime,
    ):
        scope = Path(directory).resolve()
        definition = prepare(scope)
        (scope / 'build.ycxx').write_bytes(definition.encode('utf-8'))
        env = env_for(runtime)
        cold_catalog = check_catalog(ycxx, scope, env, definition, INSPECTION_TARGETS)
        check_catalog_options(ycxx, scope, env)
        check_catalog_scopes(ycxx, scope / 'catalog-nesting', env)
        check_catalog_manifest_paths(ycxx, scope / 'catalog-paths', env)
        check_catalog_manifest_encoding(ycxx, scope / 'catalog-encoding', env)
        check_manifest_diagnostics(ycxx, scope / 'manifest-diagnostics', env)
        graph_script = check_unresolved(ycxx, scope, definition)
        (scope / '.ycxx').mkdir()
        try:
            traced_build(ycxx, scope, env, 'admit the inspection plan')
            assert check_catalog(ycxx, scope, env, definition, INSPECTION_TARGETS, warm=True) == cold_catalog
            marker = scope / 'generator-ran'
            assert marker.read_text(encoding='utf-8') == 'ran', 'build did not run the generator'
            marker.unlink()
            out = scope / '.ycxx' / 'out'
            (out / 'app').unlink()
            out.rmdir()

            # Keep the admitted rule plans while making an accidental execution observable.
            generator = scope / 'generator.sh'
            generator.write_text('#!/bin/sh\nprintf ran > "$1"\nexit 7\n', encoding='utf-8')
            snapshot = check_views(ycxx, scope, definition, graph_script)

            # Plan inspection still works with unavailable execution inputs.
            generator.unlink()
            (scope / 'schema.txt').unlink()
            assert show_json(ycxx, scope) == snapshot, 'inspection depended on action inputs being available'
            check_diff(ycxx, scope, definition, snapshot)
            assert not marker.exists(), 'inspection ran the generator'
            assert not out.exists(), 'inspection restored a removed build output'
        finally:
            run_client(ycxx, scope, env, 'ctl', 'shutdown')


if __name__ == '__main__':
    main()
