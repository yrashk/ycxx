"""ycxx.org/features/: the feature map's browser and a page per feature (#282, #1989).

The data is `tools/feature-map/feature-map json`: the same ranks, usage and coverage as the map
in the README and the tracking issue.
"""

import json
from collections import Counter
from html import escape
from urllib.parse import quote

from .layout import Page, REPO_URL
from .md import inline
from .highlight import cpp

STATUSES = ('done', 'partial', 'missing')
STANDARDS = ('C++98', 'C++11', 'C++14', 'C++17', 'C++20', 'C++23', 'C++26')
DRAFT_URL = 'https://eel.is/c++draft/'


def plain(text):
    return text.replace('`', '')


def fmt_uses(f):
    if f['uses'] is None:
        return 'core' if f['core'] else 'not measured'
    return f'{f["uses"]:,}'


def issue_link(n, issues, root=None):
    node = issues.get(n) if issues else None
    state = f' <span class="ist {node["status"]}">{escape(node["status"])}</span>' if node else ''
    title = f' {escape(node["title"])}' if node else ''
    return f'<a href="{REPO_URL}/issues/{n}">#{n}</a>{title}{state}'


def summary(text, limit=220):
    text = plain(text).strip()
    return text if len(text) <= limit else text[:limit].rsplit(' ', 1)[0] + '…'


def map_data(fm):
    """The tooltip data, keyed by the same feature IDs as the SVG links."""
    groups = {g['id']: g['name'] for g in fm['groups']}
    return {f['id']: {'n': plain(f['name']), 's': f['status'], 'r': f['rank'],
             'c': round(f['coverage'], 3), 'm': 1 if f['measured'] else 0, 'std': f['std'],
             'u': f['uses'], 'core': f['core'], 'p': f['projects'], 'x': f['examples'],
             'cases': [sum(t['expected'] == 'PASS' for t in f['coverage_tests']), len(f['coverage_tests'])],
             'g': groups[f['group']], 't': summary(f['note'])}
            for f in fm['features']}


def map_figure(fm, *, data=None, label='C++26 feature map', destination='feature'):
    data = json.dumps(map_data(fm) if data is None else data, separators=(',', ':')).replace('</', '<\\/')
    state = fm['inventory']['state']
    return ('<figure class="tm-fig"><figcaption class="tm-cap">'
            f'<span>Hover or focus a tile for details. Select it to open the {escape(destination)}.</span>'
            '<span class="tm-scroll">Scroll sideways to see the whole map.</span></figcaption>'
            f'<div class="tm" tabindex="0" role="region" aria-label="Scrollable {escape(label)}" data-state="{state}">'
            f'{fm["site_map"]}<script type="application/json">{data}</script></div></figure>')


def rows(fm, groups, root):
    out = []
    for f in fm['features']:
        text = ' '.join([f['id'], plain(f['name']), f['note'], f['ftm'], *f['clauses'], *map(str, f['issues'])]).lower()
        cl = ''.join(f'<a href="{DRAFT_URL}{escape(c)}">[{escape(c)}]</a>' for c in f['clauses'][:4])
        more = f'<span>+{len(f["clauses"]) - 4}</span>' if len(f['clauses']) > 4 else ''
        iss = ''.join(f'<a href="{REPO_URL}/issues/{n}">#{n}</a>' for n in f['issues'][:4])
        ftm = f'<span>{escape(f["ftm"])}</span>' if f['ftm'] else ''
        note = f'<div class="note">{inline(f["note"])}</div>' if f['note'] else ''
        width = 100 if f['uses'] is None else max(2, round(100 * f['impact'] / fm['max_impact']))
        out.append(
            f'<div class="fr" id="f-{f["id"]}" data-status="{f["status"]}" data-std="{f["std"]}" data-group="{f["group"]}" '
            f'data-rank="{f["rank"]}" data-uses="{-1 if f["uses"] is None else f["uses"]}" data-cov="{f["coverage"]:.3f}" '
            f'data-name="{escape(plain(f["name"]).lower())}" data-text="{escape(text)}">'
            f'<span class="rk">#{f["rank"]}</span><span class="pill {f["status"]}">{f["status"]}</span>'
            f'<div class="fx"><a class="nm" href="{root}features/{f["id"]}/">{inline(f["name"], False)}</a>'
            f'<div class="meta">{cl}{more}{ftm}{iss}</div>{note}</div>'
            f'<span class="std">{f["std"]}</span>'
            f'<span class="use">{fmt_uses(f)}<i style="width:{width}%"></i></span></div>')
    return '\n'.join(out)


def index(fm, root):
    groups = {g['id']: g['name'] for g in fm['groups']}
    counts = {s: sum(f['status'] == s for f in fm['features']) for s in STATUSES}
    gcount = {}
    for f in fm['features']:
        gcount[f['group']] = gcount.get(f['group'], 0) + 1
    cov = fm['coverage']
    inventory = fm['inventory']
    data_state = 'Verified test results' if inventory['state'] == 'measured' else 'Checked-in test expectations'
    status_chips = ''.join(
        f'<button type="button" class="chip" data-f="status" data-v="{s}" aria-pressed="false"><i class="k-{s}"></i>{s}<em>{counts[s]}</em></button>'
        for s in STATUSES)
    std_chips = ''.join(f'<button type="button" class="chip" data-f="std" data-v="{s}" aria-pressed="false">{s[3:]}</button>' for s in STANDARDS)
    group_opts = ''.join(f'<option value="{k}">{escape(v)} ({gcount.get(k, 0)})</option>' for k, v in groups.items())
    n = len(fm['features'])
    jobs = inventory.get('distinct_driver_tests', inventory['distinct_tests'])
    job_count = f' from {jobs} driver tests' if jobs != inventory['distinct_tests'] else ''
    named = inventory.get('unattributed_named_checks', 0)
    attribution = f' · {named} named checks without feature attribution' if named else ''
    bounds = (f' The score ranges from {cov["low"]:.1%} to {cov["high"]:.1%} depending on unmeasured partial features.'
              if cov["low"] != cov["high"] else '')
    return f'''<div class="label">Language support</div>
<h1>C++26 feature map</h1>
<p class="lede">ycxx tracks {n} features of the C++26 working draft. Coverage weighted by use is <strong>{cov["weighted"]:.1%}</strong>.{bounds}</p>
<div class="fb" id="fb">
  <div class="map-controls" hidden>
    <input type="search" id="fq" aria-label="Search features" placeholder="Search by feature, clause or issue">
    <div class="view-mode" role="group" aria-label="Display results">
      <button type="button" aria-pressed="true">Map</button><button type="button" aria-pressed="false">List</button>
    </div>
  </div>
  <aside class="fb-filters" hidden>
    <div><span class="h">Status</span><div class="chips">{status_chips}</div></div>
    <div><span class="h">First standard</span><div class="chips">{std_chips}</div></div>
    <div><label for="fg" class="h">Chapter</label><select id="fg"><option value="">All chapters ({n})</option>{group_opts}</select></div>
    <div><label for="fs" class="h">Order</label><select id="fs"><option value="rank">Priority rank</option><option value="uses">Uses in real code</option><option value="cov">Coverage, lowest first</option><option value="name">Name</option></select></div>
  </aside>
  <div class="map-count"><span id="fsum" aria-live="polite">{n} features</span><button type="button" hidden>Reset filters</button></div>
  {map_figure(fm)}
  <div class="fb-list">
    <div class="fr fr-head" aria-hidden="true"><span>rank</span><span>status</span><span>feature · clauses · issues</span><span>since</span><span>uses</span></div>
    <div id="frows">
{rows(fm, groups, root)}
    </div>
  </div>
</div>
<section>
<div class="sec-head"><h2>How to read the map</h2></div>
<p class="note">{data_state} for <code>{escape(fm["host"])}</code> at <code>{escape(inventory["commit"][:12])}</code> ·
<a href="{root}features/cases/">{inventory["distinct_tests"]} distinct cases</a>{job_count}{attribution} ·
{inventory["draft_skipped"]} draft examples skipped in extraction.</p>

<ul class="compact">
<li><b>Rank</b>: older and more used first, <code>score = usage + age</code>; the work list follows it (DECISIONS §6.9).</li>
<li><b>Uses</b>: matches of the feature's detector over {fm["corpus_lines"]:,} lines of {len(fm["corpus"])} projects (libycxx, ycxx and the real-world projects libycxx tests against). <i>core</i>: every program uses it.</li>
<li><b>Status</b>: judged from a probe program CI compiles and runs, the own tests, the draft examples and the open issues. <i>partial</i> means the common case works.</li>
<li><b>Coverage</b> for a partial feature uses the pass rate of its draft examples, or selected conformance cases when too few draft examples apply. The map limits partial colors to 10–90%. CI checks the case results.</li>
<li>The data is <a href="{REPO_URL}/blob/main/tools/feature-map/features.toml"><code>tools/feature-map/features.toml</code></a>; a PR that advances a feature changes its row. Raw: <a href="{root}data/features.json">data/features.json</a>.</li>
</ul>
</section>'''


def index_md(fm):
    lines = ['# ycxx features', '',
             f'Every C++ language feature of the pinned C++26 draft ({fm["draft"][:12]}), ranked older and more used first, '
             'with its status on main. Status: done, partial (the common case works) or missing. '
             f'Impact-weighted coverage: {fm["coverage"]["weighted"]:.0%}. Raw data: https://ycxx.org/data/features.json', '',
             '[Every coverage case](https://ycxx.org/features/cases/)', '',
             '| Rank | Feature | Status | Since | Uses | Clauses | Issues |', '|---:|---|---|---|---:|---|---|']
    for f in fm['features']:
        lines.append(f'| {f["rank"]} | [{f["name"].replace("|", "\\|")}](https://ycxx.org/features/{f["id"]}/index.md) | {f["status"]} | {f["std"]} | '
                     f'{fmt_uses(f)} | {", ".join(f["clauses"])} | {" ".join(f"#{n}" for n in f["issues"])} |')
    return '\n'.join(lines) + '\n'


def cases_page(fm):
    """Render every counted case, including those without a feature assignment."""
    root = '../../'
    inventory = fm['inventory']
    revision = inventory['commit']
    state = 'Verified results' if inventory['state'] == 'measured' else 'Checked-in expectations'
    labels = {feature['id']: plain(feature['name']) for feature in fm['features']}
    programs = {}
    counts = Counter()
    for row in fm['case_results']:
        path, _, check = row['id'].partition('#')
        verdict = row['outcome'] or row['expected']
        counts[verdict] += 1
        programs.setdefault(path, []).append((check, verdict, row))
    groups = []
    md = ['# Feature coverage cases', '', f'{state} for {fm["host"]} at `{revision}`.', '']
    for path, program in programs.items():
        url = f'{REPO_URL}/blob/{revision}/tests/{quote(path)}'
        md.extend([f'## [{path}]({url})', ''])
        items = []
        for check, verdict, row in program:
            name = check.replace('-', ' ') if check else 'Program result'
            attribution = ', '.join(labels[key] for key in row['features'])
            links = ', '.join(f'<a href="{root}features/{escape(key)}/">{escape(labels[key])}</a>'
                              for key in row['features'])
            md.append(f'- **{verdict}** {name}' + (f' · {attribution}' if attribution else ''))
            checks = row.get('checks', {})
            children = ''
            if checks:
                md.extend(f'  - {key} · {result or "Not measured"}' for key, result in checks.items())
                names = ' '.join(checks)
                children = ('<details class="case-extra"><summary>Checks within this result</summary><ul class="plain">'
                            + ''.join(f'<li>{escape(key.replace("-", " "))} · {escape(result or "Not measured")}</li>'
                                      for key, result in checks.items()) + '</ul></details>')
            else:
                names = ''
            items.append(f'<li data-case-result="{escape(verdict)}" data-case-search="{escape(f"{check} {name} {attribution} {names}")}">'
                         f'<span class="case-verdict case-{escape(verdict.lower())}">{escape(verdict)}</span>'
                         f'<span>{escape(name)}{children}</span><span class="muted">{links}</span></li>')
        md.append('')
        groups.append(f'<details class="case-program" data-case-path="{escape(path)}">'
                      f'<summary><a href="{escape(url)}">{escape(path)}</a> '
                      f'<span class="muted">· {len(program)} {"case" if len(program) == 1 else "cases"}</span></summary>'
                      f'<ul class="plain case-results">{"".join(items)}</ul></details>')
    options = ''.join(f'<option value="{escape(verdict)}">{escape(verdict)} ({count:,})</option>'
                      for verdict, count in sorted(counts.items()))
    total = sum(counts.values())
    body = f'''<div class="label"><a href="{root}features/">Features</a></div>
<h1>Coverage cases</h1>
<p class="lede">{total:,} cases from {inventory["distinct_driver_tests"]:,} driver tests.</p>
<p class="note">{state} for <code>{escape(fm["host"])}</code> at <code>{escape(revision[:12])}</code> ·
<a href="{root}data/features.json">JSON results</a> · <a href="{root}draft/">Draft examples and extraction skips</a></p>
<div class="case-filters" hidden>
  <label>Search cases<input type="search" id="case-query" placeholder="File, check or feature"></label>
  <label>Result<select id="case-verdict"><option value="">All results</option>{options}</select></label>
</div>
<p class="note" id="case-match-count" aria-live="polite" hidden></p>
<div id="coverage-case-list">{"".join(groups)}</div>'''
    return Page(path='features/cases/', title='Coverage cases', description='Every counted C++26 coverage case and its result.',
                nav='features', body=body, markdown='\n'.join(md), js=['coverage-cases.js'],
                llms_section='Features', optional=True)


def feature_page(f, fm, groups, issues, root, toml_lines, prev_, next_):
    clauses = fm['clause_examples']
    measured = fm['draft_measurement']['revision'] is not None
    cl = ''.join(
        f'<li><a href="{DRAFT_URL}{escape(c)}">[{escape(c)}]</a>'
        + (f' <span class="muted">{clauses[c][0]} of {clauses[c][1]} draft examples pass</span>'
           if measured and clauses.get(c, (0, 0))[1] else '')
        + f' <a class="muted" href="{root}draft/#c-{escape(c)}">coverage</a></li>' for c in f['clauses'])
    iss = ''.join(f'<li>{issue_link(n, issues)}</li>' for n in f['issues']) or '<li class="muted">none</li>'
    ok, total = f['examples']
    ex = f'{ok} of {total} pass' if total else 'none in the clauses only this feature cites'
    if fm['inventory']['state'] != 'measured':
        ex = 'measurement unavailable'
    cases = f['coverage_tests']
    observed = fm['inventory']['state'] == 'measured'
    passing = sum(t.get('outcome', t['expected']) == 'PASS' for t in cases)
    case_summary = f'{passing} of {len(cases)} ' + ('pass' if observed else 'expected to pass')
    case_links, programs = [], {}
    for case in cases:
        path, _, check = case['id'].partition('#')
        name = path.rsplit('/', 1)[-1]
        if check:
            name = f'{check.replace("-", " ")} ({name})'
        verdict = case.get('outcome', case['expected'])
        result = ('pass' if observed else 'expected pass') if verdict == 'PASS' else 'expected failure'
        url = f'{REPO_URL}/blob/main/tests/{path}'
        case_links.append((url, name, result))
        programs.setdefault(path, []).append((url, check, result, verdict))
    case_items = []
    for path, checks in programs.items():
        url = checks[0][0]
        source = f'<a href="{escape(url)}">{escape(path.rsplit("/", 1)[-1])}</a>'
        if not checks[0][1]:
            case_items.append(f'<li>{source} · {checks[0][2]}</li>')
            continue
        passed = sum(verdict == 'PASS' for _, _, _, verdict in checks)
        summary = f'{passed} of {len(checks)} ' + ('pass' if observed else 'expected to pass')
        items = ''.join(f'<li>{escape(check.replace("-", " "))} · {result}</li>'
                        for _, check, result, _ in checks)
        case_items.append(f'<li><details><summary>{source} · {summary}</summary>'
                          f'<ul class="plain">{items}</ul></details></li>')
    case_facts = (f'<div><dt>Conformance cases</dt><dd><details><summary>{case_summary}</summary>'
                  f'<ul class="plain">{"".join(case_items)}</ul></details></dd></div>') if cases else ''
    uses = (f'{f["uses"]:,} matches in {f["projects"]} of {len(fm["corpus"])} projects' if f['uses'] is not None
            else ('every program uses it' if f['core'] else 'not measured (no reliable detector)'))
    line = toml_lines.get(f['id'])
    edit = f'{REPO_URL}/blob/main/tools/feature-map/features.toml' + (f'#L{line}' if line else '')
    probe = (f'<figure class="code"><figcaption>Example program · '
             f'Tested on every push</figcaption><pre><code>{cpp(f["probe"].strip())}</code></pre></figure>'
             if f['probe'] else '<p class="note">No probe program yet.</p>')
    pn = ''.join([
        f'<a href="{root}features/{prev_["id"]}/">← #{prev_["rank"]} {inline(prev_["name"], False)}</a>' if prev_ else '<span></span>',
        f'<a href="{root}features/{next_["id"]}/">#{next_["rank"]} {inline(next_["name"], False)} →</a>' if next_ else '<span></span>'])
    body = f'''<div class="label"><a href="{root}features/">Features</a> · {escape(groups[f["group"]])}</div>
<h1>{inline(f["name"])}</h1>
<p class="lede"><span class="pill {f["status"]}">{f["status"]}</span> &nbsp;Priority rank #{f["rank"]} of {len(fm["features"])} · since {f["std"]}</p>
{f'<p>{inline(f["note"])}</p>' if f['note'] else ''}
{probe}
<h2 class="evidence">Implementation details</h2>
<dl class="facts feature-facts">
  <div><dt>Clauses</dt><dd><ul class="plain">{cl}</ul></dd></div>
  <div><dt>Draft examples</dt><dd>{ex}</dd></div>
  {case_facts}
  <div><dt>Used</dt><dd>{uses}</dd></div>
  <div><dt>Feature-test macro</dt><dd>{f'<code>{escape(f["ftm"])}</code>' if f['ftm'] else '<span class="muted">none</span>'}</dd></div>
  <div><dt>Issues</dt><dd><ul class="plain">{iss}</ul></dd></div>
</dl>
<p class="note"><a href="{edit}">Edit this row</a> in <code>tools/feature-map/features.toml</code> · <a href="index.md">as Markdown</a></p>
<nav class="pn" aria-label="By rank">{pn}</nav>'''
    md = '\n'.join([
        f'# {f["name"]}', '',
        f'- Status on main: {f["status"]}', f'- Priority rank: {f["rank"]} of {len(fm["features"])}',
        f'- Chapter: {groups[f["group"]]}', f'- Since: {f["std"]}',
        f'- Clauses: {", ".join(f"[{c}]({DRAFT_URL}{c})" for c in f["clauses"])}',
        f'- Draft examples: {ex}', f'- Used: {uses}',
        f'- Feature-test macro: {f["ftm"] or "none"}',
        f'- Issues: {", ".join(f"[#{n}]({REPO_URL}/issues/{n})" + (" " + issues[n]["title"] + " (" + issues[n]["status"] + ")" if issues and n in issues else "") for n in f["issues"]) or "none"}',
        *(['', f'Note: {f["note"]}'] if f['note'] else []),
        *(['', '## Conformance cases', '', case_summary, '',
           *(f'- {result} [{name}]({url})' for url, name, result in case_links)] if cases else []),
        *(['', '## Probe', '', '```cpp', f['probe'].strip(), '```'] if f['probe'] else []), ''])
    return Page(path=f'features/{f["id"]}/', title=plain(f['name']), description=f'{plain(f["name"])}: {f["status"]} in ycxx on main.',
                nav='features', body=body, markdown=md, llms_section='Features', optional=True)


def pages(fm, issues, toml_text, root_index='../'):
    fm = dict(fm)
    fm['max_impact'] = max(f['impact'] for f in fm['features'])
    fm['clause_examples'] = {c['clause']: c['examples'] for c in fm['clauses']}
    groups = {g['id']: g['name'] for g in fm['groups']}
    toml_lines = {}
    for i, line in enumerate(toml_text.splitlines(), 1):
        if line.startswith("id = '") or line.startswith('id = "'):
            toml_lines[line.split("'")[1] if "'" in line else line.split('"')[1]] = i
    out = [Page(path='features/', title='Features', description='Every C++26 language feature, ranked, with its status in ycxx.',
                nav='features', body=index(fm, root_index), markdown=index_md(fm), js=['map.js', 'features.js']),
           cases_page(fm)]
    feats = fm['features']
    for i, f in enumerate(feats):
        out.append(feature_page(f, fm, groups, issues, '../../', toml_lines,
                                feats[i - 1] if i else None, feats[i + 1] if i + 1 < len(feats) else None))
    return out
