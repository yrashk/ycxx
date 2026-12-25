"""The pages of ycxx.org other than the features (features.py): home, guides, draft coverage,
compatibility, pipeline, process & provenance, and the issue graph."""

import json
import re
import tomllib
from html import escape

from .layout import Page, REPO_URL, LIBYCXX_URL
from .md import section, inline
from .features import map_figure, DRAFT_URL
from .highlight import cpp


def gh(path):
    return f'{REPO_URL}/blob/main/{path}'


# ---- issues & PRs --------------------------------------------------------------------------------

def issues_page(graph):
    if graph is None:
        body = ('<div class="label">Issues &amp; PRs</div><h1>How the work connects</h1>'
                '<div class="unavailable">This build has no issue data (tools/site/build ran without <code>--fetch</code>). '
                f'The issues are on <a href="{REPO_URL}/issues">GitHub</a>.</div>')
        return Page(path='issues/', title='Issues & PRs', description='The graph of ycxx issues and pull requests.',
                    nav='issues', body=body, markdown='# ycxx issues and pull requests\n\nNo data in this build.\n')
    nodes = graph['nodes']
    n_pr = sum(n['pr'] for n in nodes)
    n_open = sum(1 for n in nodes if not n['pr'] and n['status'] != 'closed')
    kinds = {k: sum(1 for e in graph['edges'] if e[2] == k) for k in ('closes', 'sub', 'mention')}
    body = f'''<div class="label">Issues &amp; PRs</div>
<h1>How the work connects</h1>
<p class="lede">All {len(nodes) - n_pr:,} issues ({n_open} open) and {n_pr:,} pull requests, as of {graph["fetched"][:10]}.</p>
<div class="gkey" aria-label="How to read the graph">
  <div class="gk"><span class="gk-h">Items</span><span class="gk-l">
    <span class="gk-i"><svg viewBox="0 0 14 14"><circle cx="7" cy="7" r="5.5" class="gk-node"/></svg>issue</span>
    <span class="gk-i"><svg viewBox="0 0 14 14"><rect x="2" y="2" width="10" height="10" class="gk-node"/></svg>pull request</span></span></div>
  <div class="gk"><span class="gk-h">Size</span><span class="gk-l">
    <span class="gk-i"><svg viewBox="0 0 34 14" class="gk-wide"><circle cx="3.5" cy="9" r="2.5" class="gk-node"/><circle cx="12" cy="8" r="4" class="gk-node"/><circle cx="25" cy="7" r="6.5" class="gk-node"/></svg>
    text of an issue, lines a PR changes</span></span></div>
  <div class="gk"><span class="gk-h">Links</span><span class="gk-l">
    <span class="gk-i" title="a closing keyword in the source's description"><svg viewBox="0 0 26 14" class="gk-wide"><line x1="1" y1="7" x2="25" y2="7" class="gk-closes"/></svg>closes <em>{kinds["closes"]:,}</em></span>
    <span class="gk-i" title="GitHub's sub-issues, parent to child"><svg viewBox="0 0 26 14" class="gk-wide"><line x1="1" y1="7" x2="25" y2="7" class="gk-sub"/></svg>sub-issue <em>{kinds["sub"]:,}</em></span>
    <span class="gk-i" title="one names the other in its text or comments: how a follow-up links back to where it came from (DECISIONS §6.7)"><svg viewBox="0 0 26 14" class="gk-wide"><line x1="1" y1="7" x2="25" y2="7" class="gk-mention"/></svg>mentions <em>{kinds["mention"]:,}</em></span></span></div>
</div>
<div class="issue-tools">
 <div class="lookup"><input type="search" id="gq" aria-label="Find issues and pull requests" placeholder="Find by number or title"><output id="matches"></output></div>
 <div class="view-mode"><button id="network" aria-pressed="true">Graph</button><button id="rows" aria-pressed="false">List</button></div>
</div>
<div class="ig">
  <aside>
    <div><label class="h" for="gc">Color by</label><select id="gc">
      <option value="status">Status</option><option value="area">Area (pipeline stage)</option><option value="kind">Kind</option>
      <option value="ms">Milestone</option><option value="age">Month opened</option></select></div>
    <div><label class="h" for="gs">Size by</label><select id="gs">
      <option value="content">Content</option><option value="links">Links</option></select></div>
    <div><span class="h">Show</span>
      <label class="cb"><input type="checkbox" id="g-open" checked> open issues</label>
      <label class="cb"><input type="checkbox" id="g-closed"> closed issues</label>
      <label class="cb"><input type="checkbox" id="g-pr" checked> pull requests</label>
      <label class="cb"><input type="checkbox" id="g-iso"> unlinked items</label></div>
    <div><span class="h">Links</span>
      <label class="cb"><input type="checkbox" id="l-closes" checked> closes</label>
      <label class="cb"><input type="checkbox" id="l-sub" checked> sub-issue</label>
      <label class="cb"><input type="checkbox" id="l-mention" checked> mentions</label></div>
    <div><label class="h" for="ga">Area</label><select id="ga"><option value="">All areas</option></select></div>

    <div><span class="h">Legend</span><div class="legend" id="glegend"></div><p class="note" id="gcount"></p></div>
  </aside>
  <div class="canvas" id="gwrap" data-src="../data/issues.json">
    <div id="issue-list" hidden></div>
    <canvas id="gcv" aria-label="Graph of issues and pull requests"></canvas>
    <div class="zoom"><button type="button" id="zin" aria-label="Zoom in">+</button><button type="button" id="zout" aria-label="Zoom out">−</button><button type="button" id="zfit" aria-label="Reset view">⌂</button></div>
    <div class="hint" id="ghint">laying out…</div><div class="tip" id="gtip" hidden></div>
  </div>
</div>
<p class="note">The data is refreshed daily and on every push to <code>main</code>: <a href="../data/issues.json">data/issues.json</a>.</p>
{contribute_callout(graph, '../')}'''
    md = '\n'.join([
        '# ycxx issues and pull requests', '',
        f'{len(nodes) - n_pr} issues ({n_open} open) and {n_pr} pull requests as of {graph["fetched"]}.',
        'The full graph with every link is https://ycxx.org/data/issues.json: `nodes` (n, pr, title, status, areas, kind, labels, '
        'milestone, created, closed, merged, comments, text: characters of body and comments, and for PRs lines: [added, deleted] '
        'and files) and `edges` ([from, to, kind], kind one of closes, sub, mention).', '',
        '## Open issues', '', '| # | Title | Status | Areas | Kind | Milestone |', '|---:|---|---|---|---|---|',
        *[f'| [{n["n"]}]({REPO_URL}/issues/{n["n"]}) | {n["title"].replace("|", "\\|")} | {n["status"]} | {", ".join(n["areas"])} | {n["kind"]} | {n["milestone"]} |'
          for n in nodes if not n['pr'] and n['status'] != 'closed'], ''])
    return Page(path='issues/', title='Issues & PRs', description='Every ycxx issue and pull request and how they link.',
                nav='issues', body=body, markdown=md, wide=True,
                js=['vendor/d3-dispatch.min.js', 'vendor/d3-timer.min.js', 'vendor/d3-quadtree.min.js', 'vendor/d3-force.min.js', 'graph.js'])


# ---- draft coverage ------------------------------------------------------------------------------

def coverage_color(ok, total):
    if ok is None or not total:
        return 'var(--rule)'
    return f'color-mix(in oklab, var(--done) {round(100 * ok / total)}%, var(--missing))'


def draft_data(fm):
    clauses = fm['clauses']
    kids = {}
    for c in clauses:
        kids.setdefault(c['parent'], []).append(c)
    tot = {}
    measured = fm['draft_measurement']['revision'] is not None

    def total(c):
        ok, n = c['examples']
        ok = ok or 0
        skipped = c['skipped']
        for k in kids.get(c['clause'], []):
            a, b, s = total(k)
            ok += a or 0
            n += b
            skipped += s
        tot[c['clause']] = (ok if measured else None, n, skipped)
        return tot[c['clause']]
    for c in clauses:
        if c['level'] == 0:
            total(c)
    return kids, tot


def draft_page(fm):
    kids, tot = draft_data(fm)
    chapters = [c for c in fm['clauses'] if c['level'] == 0]
    feat_names = {f['id']: f['name'] for f in fm['features']}
    measurement = fm['draft_measurement']
    revision = measurement['revision']
    all_ok = sum(tot[c['clause']][0] for c in chapters) if revision else None
    all_n = sum(tot[c['clause']][1] for c in chapters)
    generated = measurement['pinned_examples'] - measurement['skipped']
    inventory = (f'The pinned draft has {measurement["pinned_examples"]} examples. '
                 f'The suite contains {generated} tests and records {measurement["skipped"]} skips.')
    unsupported = measurement['outcomes'].get('UNSUPPORTED', 0)
    if revision:
        score = (f'ycxx passed {all_ok} of {all_n} measured tests ({all_ok / all_n:.0%}).'
                 if all_n else 'This run measured no draft tests.')
        source = 'Measured' if revision == fm['checkout'] else 'Last measured'
        provenance = (f'{source} on {fm["host"]} at '
                      f'<a href="{REPO_URL}/commit/{revision}"><code>{revision[:12]}</code></a>.')
        provenance_md = f'{source} on {fm["host"]} at [{revision[:12]}]({REPO_URL}/commit/{revision}).'
        legend = 'Each square is a leaf clause. Red means none passed, blue means all passed, and gray marks clauses without measured tests.'
    else:
        score = 'Measured coverage is unavailable for this build.'
        provenance = ''
        provenance_md = ''
        legend = ''
    exclusions = []
    if unsupported:
        exclusions.append(f'The run reported {unsupported} tests as unsupported.')
    if revision and measurement['unmeasured']:
        exclusions.append(f'{measurement["unmeasured"]} generated tests were outside the measured plan.')
    exclusions = ' '.join(exclusions)

    def score_for(ok, n):
        return f'{ok}/{n}' if ok is not None and n else '—'

    def leaves(c):
        ks = kids.get(c['clause'], [])
        return [c] if not ks else [x for k in ks for x in leaves(k)]
    cards, details = [], []
    for ch in chapters:
        ok, n, skipped = tot[ch['clause']]
        cells = ''.join(
            f'<a href="#c-{escape(x["clause"])}" style="background:{coverage_color(*x["examples"])}" '
            f'title="[{escape(x["clause"])}] {escape(x["title"])}: {score_for(*x["examples"])}"></a>' for x in leaves(ch))
        chapter_score = f'{ok} of {n} tests pass · {ok / n:.0%}' if ok is not None and n else f'{n} tests'
        chapter_score += f' · {skipped} skipped'
        cards.append(f'<div class="dc-ch"><b><a href="#c-{ch["clause"]}">{escape(ch["title"])} [{ch["clause"]}]</a></b>'
                     f'<small>{chapter_score}</small><div class="dc-cells">{cells}</div></div>')
        rows = []

        def walk(c):
            a, b, s = tot[c['clause']]
            owners = ', '.join(f'<a href="../features/{f}/">{inline(feat_names[f], False)}</a>' for f in c['features'] if f in feat_names)
            bar = f'<div class="bar"><i style="width:{100 * a / b:.0f}%"></i></div>' if a is not None and b else ''
            rows.append(f'<tr class="l{c["level"]}" id="c-{escape(c["clause"])}"><td><a href="{DRAFT_URL}{escape(c["clause"])}">[{escape(c["clause"])}]</a></td>'
                        f'<td>{escape(c["title"])}</td><td class="num">{score_for(a, b)}</td><td class="r">{bar}</td>'
                        f'<td class="num">{s}</td><td>{owners}</td></tr>')
            for k in kids.get(c['clause'], []):
                walk(k)
        for k in kids.get(ch['clause'], []):
            walk(k)
        details.append(f'<details class="dc-chapter" id="c-{ch["clause"]}"><summary><b>{escape(ch["title"])} [{ch["clause"]}]</b>'
                       f'<span>{chapter_score}</span></summary>'
                       '<div class="table-wrap"><table class="data dc"><thead><tr><th>Clause</th><th>Title</th><th class="num">Pass</th>'
                       '<th></th><th class="num">Skipped</th><th>Feature</th></tr></thead>'
                       f'<tbody>{"".join(rows)}</tbody></table></div></details>')
    body = f'''<div class="label">Draft coverage</div>
<h1>C++26 draft coverage</h1>
<p class="lede">The C++ working draft's own examples, extracted from its LaTeX sources at
<a href="https://github.com/cplusplus/draft/tree/{fm["draft"]}"><code>{fm["draft"][:10]}</code></a>, form the
<a href="{gh("tests/draft/README.md")}">draft suite</a>. {inventory} {score} {provenance}</p>
<p><a href="../data/draft-coverage.json">Per-example results and skip reasons (JSON)</a></p>
<div class="lookup" hidden><input type="search" aria-label="Find a draft clause" placeholder="Find a clause by name or title"><output aria-live="polite"></output></div>
<div class="dc-chapters">{"".join(cards)}</div>
<p class="note">{legend} {exclusions} An example can need features beyond its own clause.
See <a href="{gh("tests/draft/DISAGREEMENTS.md")}"><code>DISAGREEMENTS.md</code></a> for GCC and Clang results.</p>
{"".join(details)}'''
    md = ['# Draft coverage', '',
          f'The C++ working draft\'s examples (pinned at {fm["draft"]}) as tests. {inventory} {score} {exclusions}'.rstrip(), '',
          *([provenance_md, ''] if provenance_md else []),
          '[Per-example results and skip reasons (JSON)](https://ycxx.org/data/draft-coverage.json)', '',
          '| Clause | Title | Passing | Tests | Skipped |', '|---|---|---:|---:|---:|']
    for c in fm['clauses']:
        a, b, s = tot[c['clause']]
        md.append(f'| {"  " * c["level"]}[{c["clause"]}] | {c["title"]} | {a if a is not None else "—"} | {b} | {s} |')
    data = {'draft': fm['draft'], 'checkout': fm['checkout'], 'host': fm['host'], 'passing': all_ok, 'examples': all_n,
            **measurement,
            'clauses': [{**c, 'subtree': list(tot[c['clause']][:2]), 'subtree_skipped': tot[c['clause']][2]}
                        for c in fm['clauses']]}
    return Page(path='draft/', title='Draft coverage', description='The C++ working draft\'s examples ycxx passes, clause by clause.',
                nav='draft', body=body, js=['clauses.js'], markdown='\n'.join(md) + '\n'), data


# ---- compatibility -------------------------------------------------------------------------------

ENTRY_STATUS = {
    'selectable': 'implemented: -fcompat selects the behavior',
    'partial': 'implemented for part of the case',
    'recorded': 'a known difference without a mode rule yet',
    'shared': 'a deliberate policy common to every mode',
}


MODES = ('spec', 'gcc', 'clang')
EXAMPLE_LINES = 80   # an own test longer than this is linked, not shown


def compat_examples(repo, d):
    """[(title, code, source)]: the entry's curated `example`, its `probe` and the own tests in
    its evidence (tests/own/), each a program CI compiles in the modes the entry covers."""
    out = []
    if d.get('example'):
        out.append(('Example', d['example'].strip(), None))
    if d.get('probe'):
        out.append(('Probe', d['probe'].strip(), None))
    for e in d.get('evidence', []):
        f = repo / e
        if e.startswith('tests/own/') and f.is_file():
            text = f.read_text()
            if len(text.splitlines()) <= EXAMPLE_LINES:
                out.append((e.rsplit('/', 1)[-1], text.rstrip(), e))
    return out


def compat_page(repo):
    data = tomllib.loads((repo / 'docs/compatibility.toml').read_text())
    divs = data['divergence']
    counts = {s: sum(d['status'] == s for d in divs) for s in ENTRY_STATUS}
    chips = ''.join(f'<button type="button" class="chip" data-v="{s}" aria-pressed="false">{s}<em>{counts[s]}</em></button>' for s in ENTRY_STATUS)
    rows = []
    for d in divs:
        modes = ''.join(
            f'<div class="cm"><h4>{m} <span class="ms {escape(d["mode_status"].get(m, ""))}">{escape(d["mode_status"].get(m, ""))}</span></h4>'
            f'<p>{inline(d.get(m, ""))}</p>'
            + (f'<p class="note">Observed: {inline(d[m + "_observed"])}</p>' if d.get(m + '_observed') else '') + '</div>'
            for m in MODES)
        examples = compat_examples(repo, d)
        ex = ''
        if examples:
            ex = (f'<details class="cx"><summary>{"Example" if len(examples) == 1 else f"{len(examples)} examples"}</summary>'
                  + ''.join(f'<figure class="code"><figcaption>{escape(t)}'
                            + (f' · <a href="{gh(src)}">{escape(src)}</a>' if src else '') + '</figcaption>'
                            f'<pre><code>{cpp(code)}</code></pre></figure>' for t, code, src in examples) + '</details>')
        extra = ''
        if d.get('limits') or d.get('prior') or d.get('evidence'):
            ev = ', '.join(f'<a href="{gh(e)}"><code>{escape(e)}</code></a>' if re.match(r'^[\w.-]+(/[\w.+-]+)+$', e) else inline(e)
                           for e in d.get('evidence', []))
            extra = ('<details class="cx"><summary>Details</summary>'
                     + (f'<p class="note"><b>Before:</b> {inline(d["prior"])}</p>' if d.get('prior') else '')
                     + (f'<p class="note"><b>Limits:</b> {inline(d["limits"])}</p>' if d.get('limits') else '')
                     + (f'<p class="note"><b>Evidence:</b> {ev}</p>' if ev else '') + '</details>')
        text = ' '.join(str(d.get(k, '')) for k in ('id', 'reference', 'spec', 'gcc', 'clang', 'limits', 'probe')).lower()
        rows.append(f'<article class="cd" id="{escape(d["id"])}" data-status="{d["status"]}" data-text="{escape(text)}">'
                    f'<header><a class="cid" href="#{escape(d["id"])}">{escape(d["id"])}</a><span class="ms es">{escape(d["status"])}</span>'
                    f'<span class="cref">{inline(d["reference"])}</span></header>'
                    f'<div class="cms">{modes}</div>{ex}{extra}</article>')
    body = f'''<div class="label">Compatibility</div>
<h1>Compare compiler behavior</h1>
<p class="lede">Where GCC and Clang disagree with the draft or the ABI, <code>-fcompat=spec|gcc|clang</code> picks whose
behavior a translation unit gets. <code>spec</code>, the default, follows the pinned draft and the published ABI;
<code>gcc</code> follows {escape(data["observed_gcc"])} and <code>clang</code> {escape(data["observed_clang"])}.
{len(divs)} known divergences are recorded in <a href="{gh("docs/compatibility.toml")}"><code>docs/compatibility.toml</code></a>.</p>
<div class="cf"><div class="chips" id="cchips">{chips}</div><input type="search" id="cq" placeholder="Search by keyword, clause or issue" aria-label="Search the divergences"></div>
<p class="note" id="csum"></p>
<div id="crows">{"".join(rows)}</div>
<dl class="facts">{"".join(f'<div><dt>{escape(k)}</dt><dd>{escape(v)}</dd></div>' for k, v in ENTRY_STATUS.items())}
{"".join(f'<div><dt>{escape(k)}</dt><dd>{escape(v)}</dd></div>' for k, v in data["mode_status_values"].items())}</dl>
<p class="note">Raw: <a href="../data/compatibility.json">data/compatibility.json</a>. The extensions available in every mode are in <a href="../guides/extensions/">Extensions</a>.</p>'''
    md = ['# ycxx compatibility modes', '',
          '`-fcompat=spec|gcc|clang` selects whose behavior a translation unit gets where GCC and Clang differ from the draft. '
          f'{len(divs)} divergences. Raw data: https://ycxx.org/data/compatibility.json', '']
    for d in divs:
        md += [f'## {d["id"]}', '', f'- Status: {d["status"]}', f'- Reference: {d["reference"]}',
               *[f'- {m} ({d["mode_status"].get(m, "")}): {d.get(m, "")}' for m in MODES],
               *([f'- Limits: {d["limits"]}'] if d.get('limits') else []), '']
        for t, code, src in compat_examples(repo, d):
            md += [f'{t}' + (f' ({src})' if src else '') + ':', '', '```cpp', code, '```', '']
    return Page(path='compatibility/', title='Compatibility', description='How ycxx follows the draft, GCC or Clang where they differ.',
                nav='compatibility', body=body, markdown='\n'.join(md), js=['filter.js']), data


# ---- pipeline ------------------------------------------------------------------------------------

STAGE_OF = {'FunctionIr': 'l1', 'FunctionGen': 'l1', 'Lower': 'l2', 'Codegen': 'code', 'Optimized': 'code'}
STAGES = (('l1', 'L1 IR'), ('l2', 'L2 IR'), ('code', 'Machine code'))


def ir(text):
    """L1 and L2 IR and the instruction listing, lightly colored: values, numbers, labels and
    opcodes, the listing's offsets and words."""
    out = []
    for line in text.splitlines():
        m = re.match(r'^(\s*)([0-9a-f]+:)(\s+)([0-9a-f]{8}(?: [0-9a-f]{2})*)(\s+)(\S+)(.*)$', line)
        if m:   # an instruction: offset, words, mnemonic, operands
            out.append(f'{m.group(1)}<span class="t-c">{escape(m.group(2))}</span>{m.group(3)}<span class="t-c">{escape(m.group(4))}</span>'
                       f'{m.group(5)}<span class="t-k">{escape(m.group(6))}</span>{_operands(m.group(7))}')
            continue
        out.append(_operands(line, opcode=True))
    return '\n'.join(out)


def _operands(text, opcode=False):
    s = escape(text)
    s = re.sub(r'(%\d+|\^\d+|@\d+)', r'<span class="t-v">\1</span>', s)
    s = re.sub(r'(?<![\w%^@#x])(-?\d+)(?![\w])', r'<span class="t-n">\1</span>', s)
    if opcode:
        s = re.sub(r'(=\s*)([a-z][\w.]*)', r'\1<span class="t-k">\2</span>', s, count=1)
        s = re.sub(r'^(\s*)(ret|br|jmp|call|store|func)\b', r'\1<span class="t-k">\2</span>', s)
    return s


def flow(p, h):
    """The source beside each function's L1 IR, L2 IR and machine code, joined by ribbons
    (assets/pipeline.js draws them from the functions' source spans)."""
    cold, rb = p.get('cold', {}), p.get('rebuild', {})
    fns = sorted(cold.get('functions', []), key=lambda f: (f['line'], f['name']))
    owner = {}
    for j, f in enumerate(fns):
        for ln in range(f['line'], (f['end_line'] or f['line']) + 1):
            owner.setdefault(ln, j)
    again = {}
    for x in rb.get('reran', []):
        st = STAGE_OF.get(x['kind'])
        if st:
            prev = again.get((x['key'], st))
            again[(x['key'], st)] = 'executed' if 'executed' in (prev, x['outcome']) else x['outcome']
    edit_line = p['edit']['line']
    src = ''.join(
        f'<span class="ln{" fl-" + str(owner[i]) if i in owner else ""}{" edited" if i == edit_line else ""}" data-l="{i}"'
        + (f' data-fn="{owner[i]}"' if i in owner else '') + f'><i>{i}</i>{cpp(line) or " "}</span>'
        for i, line in enumerate(p['source'].rstrip('\n').split('\n'), 1))
    cols = [f'<div class="fcol fcol-src"><h4>Source</h4><pre><code>{src}</code></pre></div>']
    for k, title in STAGES:
        blocks = []
        for j, f in enumerate(fns):
            o = again.get((f['name'], k))
            badge = ('<em class="ag ran">ran again</em>' if o == 'executed' else
                     '<em class="ag cut">cut off</em>' if o == 'cutoff' else '<em class="ag kept">reused</em>')
            blocks.append(f'<div class="blk fl-{j}" data-fn="{j}"><header><b>{escape(f["name"])}</b>{badge}</header>'
                          f'<pre>{ir(f.get(k, "") or "—")}</pre></div>')
        cols.append(f'<div class="fcol"><h4>{title}</h4>{"".join(blocks)}</div>')
    spans = json.dumps([{'name': f['name'], 'line': f['line'], 'end': f['end_line'] or f['line']} for f in fns])
    return (f'<div class="flow" data-fns="{escape(spans)}"><svg class="flow-svg" aria-hidden="true"></svg>{"".join(cols)}</div>'
            '<p class="note">Ribbons join each function\'s source to what each stage made of it; hover one to follow it. '
            'Badges: what the edit on the highlighted line made the engine do for that function at that stage.</p>')


def pipeline_page(pipes):
    """`pipes`: {host: the JSON tools/site/pipeline-trace wrote}, possibly empty."""
    stages = ('<div class="stages">'
              '<div><b>Preprocess &amp; parse</b><small>tokens, items, the AST</small></div>'
              '<div><b>Semantics</b><small>lookup, overloads, templates, constant evaluation</small></div>'
              '<div><b>L1 IR</b><small>the function as ycxx\'s own IR</small></div>'
              '<div><b>L2 IR</b><small>lowered to machine-level operations</small></div>'
              '<div><b>Code &amp; link</b><small>instructions, the object, the executable</small></div></div>')
    md = ['# The ycxx pipeline', '', 'One program followed from source to machine code, recorded by CI on main with '
          '`ycxx cxx --trace-engine=json`. Raw data: https://ycxx.org/data/pipeline.json', '']
    if not pipes:
        body = (f'<div class="label">Pipeline</div><h1>From source to machine code</h1>{stages}'
                '<div class="unavailable">No recorded trace in this build: CI records one on every push to <code>main</code> '
                f'(<a href="{gh("tools/site/pipeline-trace")}"><code>tools/site/pipeline-trace</code></a>), and the next deploy shows it.</div>')
        return Page(path='pipeline/', title='Pipeline', description='One program followed through ycxx from source to machine code.',
                    nav='pipeline', body=body, markdown='\n'.join(md + ['No recorded trace in this build.', '']))
    order = [
        'darwin-arm64', 'linux-x86_64', 'linux-arm64',
        'linux-x86_64-ycxx', 'linux-arm64-ycxx',
        'wasm32', 'wasm32-wasip1', 'wasm64', 'wasm64-wasip1',
    ]
    hosts = [h for h in order if h in pipes] + sorted(h for h in pipes if h not in order)
    first = pipes[hosts[0]]
    src = first['source']
    tabs = '<nav class="tabs" aria-label="Target">' + ''.join(
        f'<a href="#{h}"{" aria-current=\"true\"" if i == 0 else ""}>{escape(pipes[h].get("target") or h)}</a>' for i, h in enumerate(hosts)) + '</nav>'
    panels = []
    for i, h in enumerate(hosts):
        p = pipes[h]
        cold, re_ = p.get('cold', {}), p.get('rebuild', {})
        fns = []
        for f in cold.get('functions', []):
            cols = ''.join(f'<div><h4>{t}</h4><pre>{escape(f.get(k, "") or "—")}</pre></div>'
                           for k, t in (('l1', 'L1 IR'), ('l2', 'L2 IR'), ('code', 'Machine code')))
            fns.append(f'<article class="fn"><header><b>{escape(f["name"])}</b><span>area.cpp:{f["line"]}–{f["end_line"]}</span></header><div class="cols">{cols}</div></article>')
        s = cold.get('summary', {})
        outcomes = re_.get('outcomes', {})
        totals = {}
        for kind, o in outcomes.items():
            for k, v in o.items():
                totals[k] = totals.get(k, 0) + v
        reran = [x for x in re_.get('reran', []) if x['outcome'] == 'executed']
        cut = [x for x in re_.get('reran', []) if x['outcome'] == 'cutoff']
        run = p.get('run', {})
        edit = p['edit']
        rerun_list = ''.join(f'<li><code>{escape(x["kind"])}</code> {escape(x["key"])}' + (f' <span class="muted">line {x["line"]}</span>' if x['line'] else '') + '</li>'
                             for x in reran[:40])
        panels.append(f'''<div class="pipe-panel" id="{h}"{"" if i == 0 else " hidden"}>
<dl class="facts">
  <div><dt>Target</dt><dd><code>{escape(p.get("target", ""))}</code> · {escape(p.get("version", ""))}</dd></div>
  <div><dt>Cold build</dt><dd>{s.get("events", cold.get("events", 0)):,} queries · {s.get("executed", 0):,} executed · {s.get("total_ns", 0) / 1e6:,.1f} ms</dd></div>
  <div><dt>Ran</dt><dd>{f'exit status {run["exit"]}' if run else 'not run'}{' (the expected 0: 3 × (1 + 4 + 9) = 42)' if run.get("exit") == 0 else ''}</dd></div>
  <div><dt>Edit</dt><dd>line {edit["line"]}: <code>{escape(edit["before"])}</code> → <code>{escape(edit["after"])}</code></dd></div>
  <div><dt>Rebuild</dt><dd>{re_.get("events", 0):,} queries: {totals.get("executed", 0)} executed, {totals.get("cutoff", 0)} cut off early, {totals.get("reused", 0) + totals.get("verified", 0) + totals.get("durable", 0):,} reused or verified · {re_.get("summary", {}).get("total_ns", 0) / 1e6:,.1f} ms</dd></div>
</dl>
<details class="recomputed"><summary>Queries repeated after the edit</summary>
<ul class="compact">{rerun_list or '<li class="muted">nothing recorded</li>'}</ul>
{f'<p class="note">{len(cut)} queries ran again but produced the value they had, so nothing that read them ran (early cutoff).</p>' if cut else ''}
</details>
<h3>Each function, stage by stage</h3>
{f'<p class="note">Disassembly below each summary is <code>{escape(p["code_from"])}</code>.</p>' if p.get("code_from") else ''}
{flow(p, h) if fns else '<p class="unavailable">The trace carried no function values.</p>'}
</div>''')
        md += [f'## {p.get("target", h)}', '', f'- ycxx: {p.get("version", "")}', f'- Commit: {p.get("commit", "")}',
               f'- Cold build: {s.get("executed", 0)} queries executed, exit {cold.get("exit")}',
               f'- Edit at line {edit["line"]}: `{edit["before"]}` → `{edit["after"]}`',
               f'- Rebuild: {totals.get("executed", 0)} executed, {totals.get("cutoff", 0)} cut off', '']
        for f in cold.get('functions', []):
            md += [f'### {f["name"]}', '', 'L1 IR:', '', '```', f.get('l1', ''), '```', '', 'L2 IR:', '', '```', f.get('l2', ''), '```',
                   '', 'Machine code:', '', '```', f.get('code', ''), '```', '']
    body = f'''<div class="label">Pipeline</div>
<h1>From source to machine code</h1>
<p class="lede">Follow <a href="{gh("tools/site/pipeline/area.cpp")}"><code>area.cpp</code></a> through the compiler. On each push, CI records a full build, edits one line and traces the rebuild on each target.</p>
{stages}
{tabs}
{"".join(panels)}
<p class="note">Raw: <a href="../data/pipeline.json">data/pipeline.json</a>. The trace's format: <a href="../guides/trace-format/">The engine trace's JSON Lines</a>.</p>'''
    md[4:4] = ['```cpp', src.rstrip(), '```', '']
    return Page(path='pipeline/', title='Pipeline', description='One program followed through ycxx from source to machine code.',
                nav='pipeline', body=body, markdown='\n'.join(md), js=['tabs.js', 'pipeline.js'], wide=True)


# ---- guides --------------------------------------------------------------------------------------

def guide_pages(repo, renderer, config):
    """The guides: each a file in docs/guide/ (DECISIONS §6.8) rendered as it is; then the
    reference documents."""
    listed = {g['path'] for g in config['guide']}
    unlisted = sorted(p.relative_to(repo).as_posix() for p in (repo / 'docs/guide').glob('*.md')
                      if p.relative_to(repo).as_posix() not in listed)
    if unlisted:
        raise SystemExit(f'tools/site/guides.toml: list {", ".join(unlisted)} as a [[guide]]')
    guides = []
    for g in config['guide']:
        text = (repo / g['path']).read_text()
        m = re.match(r'# (.*)\n', text)
        g = {**g, 'title': g.get('title') or (m.group(1) if m else g['slug'])}
        guides.append((g, re.sub(r'\A# .*\n', '', text), g['path']))
    pages_ = []
    sub = [(g['title'], f'guides/{g["slug"]}/') for g, _, _ in guides]
    sub_docs = [(d['title'], f'guides/{d["slug"]}/') for d in config.get('document', [])]
    chapters = sub + sub_docs
    for i, (title, path) in enumerate(chapters):
        reference = i >= len(guides)
        if reference:
            g = config['document'][i - len(guides)]
            source = g['path']
            text = re.sub(r'^# .*\n', '', (repo / source).read_text())
        else:
            g, text, source = guides[i]
        docs = ''
        for doc_path in g.get('documents', []):
            doc = next(d for d in config['document'] if d['path'] == doc_path)
            docs += f'<a href="../{doc["slug"]}/">{escape(doc["title"])} →</a>'
        if docs:
            docs = f'<nav class="related" aria-label="Related references"><b>Reference</b>{docs}</nav>'
        pager = ''
        for j, label in ((i - 1, '← Previous'), (i + 1, 'Next →')):
            if 0 <= j < len(chapters):
                name, destination = chapters[j]
                pager += f'<a href="../../{destination}"><small>{label}</small>{escape(name)}</a>'
        kind = 'Reference' if reference else 'Guide'
        body = (f'<div class="label"><a href="../">Compiler guides</a> / {kind} {i+1:02} of {len(chapters):02}</div>'
                f'<h1>{escape(title)}</h1><p class="lede">{inline(g["summary"])}</p>'
                f'<nav class="doc-tools"><a href="{gh(source)}">View source →</a>'
                f'<a href="index.md">Markdown</a><a href="../../try/">Open playground →</a></nav>'
                f'<div class="prose">{renderer.html(text, source, "../../")}</div>{docs}'
                f'<nav aria-label="Guide sequence" class="pager">{pager}</nav>')
        md = f'# {title}\n\n' + ('' if reference else g['summary'] + '\n\n') + renderer.markdown(text, source)
        pages_.append(Page(path=path, title=title, description=g['summary'], nav='guides', body=body,
                           markdown=md, sub=chapters, llms_section=kind if reference else 'Guides'))
    cards = ''.join(f'<a class="card" href="{g["slug"]}/"><h3>{escape(g["title"])}</h3><p>{inline(g["summary"])}</p></a>' for g, _, _ in guides)
    refs = ''.join(f'<a class="card" href="{d["slug"]}/"><h3>{escape(d["title"])}</h3><p>{inline(d["summary"])}</p></a>' for d in config.get('document', []))
    body = f'''<div class="label">Documentation</div><h1>Compiler guides</h1>
<p class="lede">Build a program, understand a diagnostic, or see what ycxx supports today.</p>
<div class="directory">
  <div class="lookup" hidden>
    <svg width="20" height="20" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2" fill="none" aria-hidden="true"><circle cx="10" cy="10" r="7"/><path d="M15 15l6 6"/></svg>
    <input type="search" aria-label="Search guides and references" placeholder="Search guides and references">
    <output aria-live="polite"></output>
  </div>
  <p class="empty" hidden>No matches. Try “Linux”, “templates” or “linking”.</p>
  <div class="entries"><h2>Guides</h2>{cards}</div>
  <div class="entries"><h2>Reference</h2>{refs}</div>
</div>'''
    md = ['# ycxx guides', ''] + [f'- [{g["title"]}](https://ycxx.org/guides/{g["slug"]}/index.md): {g["summary"]}' for g, _, _ in guides] + \
        ['', '## Reference', ''] + [f'- [{d["title"]}](https://ycxx.org/guides/{d["slug"]}/index.md): {d["summary"]}' for d in config.get('document', [])]
    pages_.insert(0, Page(path='guides/', title='Guides', description='What ycxx can do today, by topic.', nav='guides', body=body,
                          markdown='\n'.join(md) + '\n', js=['directory.js']))
    return pages_


# ---- process & provenance ------------------------------------------------------------------------

def process_page(repo, renderer, graph):
    text = (repo / 'site/pages/process.md').read_text()
    title = re.match(r'# (.*)', text).group(1)
    text = re.sub(r'\A# .*\n', '', text)
    numbers = ''
    if graph:
        n = graph['nodes']
        prs = sum(1 for x in n if x['pr'] and x['status'] == 'merged')
        closed = sum(1 for x in n if not x['pr'] and x['status'] == 'closed')
        numbers = (f'<div class="stats"><div><b>{prs:,}</b><span>PRs merged</span><small>each reviewed P0–P2</small></div>'
                   f'<div><b>{closed:,}</b><span>issues closed</span><small>every unit of work has one</small></div>'
                   f'<div><b>{len(graph["edges"]):,}</b><span>links</span><small>closes, sub-issues, follow-ups</small></div></div>')
    stages = [('provenance', 'Sources', 'Draft & specifications'), ('how-a-change-is-made', 'Change', 'Issue & failing test'),
              ('oracles-strongest-first', 'Evidence', 'Check the rule'), ('testing-two-loops', 'Verification', 'Local tests & CI'),
              ('learning-from-mistakes', 'Feedback', 'Record the lesson')]
    flow = ''.join(f'<a href="#{anchor}"><b>{label}</b>{caption}</a>' for anchor, label, caption in stages)
    body = (f'<div class="label">Process &amp; provenance</div><h1>{escape(title)}</h1>'
            '<p class="lede">Follow a change from the C++ specification to a tested compiler feature.</p>'
            f'<nav class="workflow" aria-label="Follow a change">{flow}</nav>{numbers}'
            '<nav class="doc-tools"><a href="../issues/">Browse the issue graph →</a>'
            '<a href="#models-and-escalation">Models and escalation</a><a href="../contribute/">Join the project →</a></nav>'
            f'<div class="prose">{renderer.html(text, "site/pages/process.md", "../")}</div>')
    return Page(path='process/', title='Process & provenance', description='How ycxx is written: agents, the draft, oracles, and what is never read.',
                nav='process', body=body, markdown=f'# {title}\n\n' + renderer.markdown(text, 'site/pages/process.md'))


# ---- home ----------------------------------------------------------------------------------------

TARGETS_TABLE = [
    ('arm64-apple-darwin', 'AArch64', 'Mach-O', 'Native linker', 'Hosted executables &amp; dylibs, zero-SDK C23/POSIX cross-compile (<code>macos&lt;ver&gt;</code>), Clang/GCC interop'),
    ('x86_64-pc-linux-gnu', 'x86-64', 'ELF', 'Native linker', 'Hosted &amp; static executables, shared libraries, zero-sysroot dynamic cross-links via in-memory glibc ABI manifests (<code>-gnu.&lt;ver&gt;</code>)'),
    ('aarch64-unknown-linux-gnu', 'AArch64', 'ELF', 'Native linker', 'Hosted &amp; static executables, shared libraries, binary128 <code>long double</code>, zero-sysroot dynamic cross-links (<code>-gnu.&lt;ver&gt;</code>)'),
    ('x86_64-linux-ycxx', 'x86-64', 'ELF', 'Native linker', 'Zero-libc static Linux executables backed by libycxx&rsquo;s direct-syscall Linux PAL (no glibc or musl)'),
    ('aarch64-linux-ycxx', 'AArch64', 'ELF', 'Native linker', 'Zero-libc static Linux executables backed by libycxx&rsquo;s direct-syscall Linux PAL (no glibc or musl)'),
    ('wasm32-unknown-unknown', 'Wasm32', 'WebAssembly 3.0', 'Native static linker', 'Freestanding <code>.wasm</code> modules &amp; archives, <code>linking</code> v2 relocatable objects, <code>wasm-ld</code> interop'),
    ('wasm32-wasip1', 'Wasm32', 'WebAssembly 3.0', 'Native static linker', 'Self-contained WASI Preview 1 commands &amp; reactors via libycxx raw-WASI PAL (zero sysroot, optional <code>--sysroot</code>)'),
    ('wasm64-unknown-unknown', 'Wasm64', 'WebAssembly 3.0', 'Native static linker', 'Freestanding Memory64 / Table64 (LP64) <code>.wasm</code> modules &amp; relocatable objects'),
    ('wasm64-wasip1', 'Wasm64', 'WebAssembly 3.0', 'Native static linker', 'Self-contained WASI Preview 1 commands &amp; reactors via libycxx raw-WASI PAL (no C sysroot)'),
]


def targets_section():
    rows = ''.join(
        f'<tr><td><code>{triple}</code></td><td>{arch}</td><td>{fmt}</td><td>{linker}</td><td>{scope}</td></tr>'
        for triple, arch, fmt, linker, scope in TARGETS_TABLE
    )
    return (
        '<section id="targets">'
        '<div class="sec-head"><span class="no">01</span><h2>Targets &amp; cross-compilation</h2><a class="more" href="guides/cross-compilation/">Cross-compilation guide →</a></div>'
        '<p>One binary compiles, assembles, archives and links for native hosts and WebAssembly without calling an external toolchain. '
        'Cross-compile with <code>--target=&lt;triple&gt;</code> from any host — with zero sysroot setup for standard C++ and WASI, '
        'bundled clean-room C23/POSIX headers, in-memory glibc ABI manifests for dynamic ELF links, direct-syscall static Linux binaries '
        '(<code>*-linux-ycxx</code>), and declarative <code>--sdk=&lt;dir&gt;</code> bundles when you need vendor platform APIs.</p>'
        '<div class="table-wrap"><table class="data">'
        '<thead><tr><th>Target</th><th>Architecture</th><th>Format</th><th>Linker</th><th>What works</th></tr></thead>'
        f'<tbody>{rows}</tbody></table></div>'
        '<p class="note">See <a href="guides/cross-compilation/">Cross-compilation</a> for the four-tier architecture, '
        'OS/libc version-floor diagnostics, and a detailed comparison with Zig, or <a href="try/">try cross-compiling in your browser</a> '
        '(including running cross-compiled x86-64 ELFs via <code>box64</code>). '
        'Also see <a href="guides/linking/">Objects, linking and the ABI</a> and <a href="guides/wasm-target/">WebAssembly targets</a>.</p>'
        '</section>'
    )


def trace_lines(pipes):
    """The compiler trace: the recorded trace when CI made one, else a labelled example."""
    p = pipes.get('darwin-arm64') or next(iter(pipes.values()), None)
    if not p or not p.get('cold', {}).get('functions'):
        return None
    cold, rb = p['cold'], p.get('rebuild', {})
    s = cold.get('summary', {})
    lines = ['<span class="a">$</span> <b>ycxx cxx --trace-engine area.cpp -o area</b>',
             f'<span class="ok">●</span> {s.get("events", cold["events"]):,} queries · {s.get("executed", 0):,} executed · {s.get("total_ns", 0) / 1e6:,.0f} ms']
    for f in cold['functions'][:4]:
        words = len(re.findall(r'\b[0-9a-f]{8}\b', f.get('code', '')))
        lines.append(f'<span class="a">⇢</span> codegen <b>{escape(f["name"][:28])}</b>' + (f'  {words} instructions' if words else ''))
    if 'run' in p:
        lines.append(f'<span class="ok">✓</span> ./area exits {p["run"]["exit"]}')
    e = p['edit']
    lines.append(f'<b>edit</b>  area.cpp:{e["line"]}  {escape(e["after"][:40])}')
    tot = {}
    for o in rb.get('outcomes', {}).values():
        for k, v in o.items():
            tot[k] = tot.get(k, 0) + v
    lines.append(f'<span class="a">↻</span> {tot.get("executed", 0)} executed · {tot.get("cutoff", 0)} cut off · '
                 f'{tot.get("reused", 0) + tot.get("verified", 0) + tot.get("durable", 0):,} reused')
    lines.append(f'<span class="ok">✓</span> rebuilt in {rb.get("summary", {}).get("total_ns", 0) / 1e6:,.0f} ms')
    return lines, p.get('target', '')


EXAMPLE_TRACE = [
    '<span class="a">$</span> <b>ycxx cxx --watch --trace-engine app.cpp -o app</b>',
    '<span class="ok">●</span> resident · watching app.cpp and 14 headers',
    '<b>edit</b>  app.cpp:42   area() body changed',
    '<span class="a">↻</span> parse app.cpp · sema area · ir area',
    '<span class="a">=</span> early cutoff: Circle\'s layout unchanged',
    '<span class="a">⇢</span> codegen area()   link app',
    '<span class="ok">✓</span> app rebuilt',
]


DEMO_GIF = 'assets/ycxx-watch-ir-codegen.gif'


def demo_section(recorded):
    """The recorded session (data/demo.cast, played by asciinema-player), else the README's GIF."""
    if recorded:
        player = ('<div class="demo" id="demo" data-cast="data/demo.cast" role="img" aria-label="A recorded terminal: '
                  'vim edits a file while ycxx, resident, rebuilds it and its trace browser shows each function\'s IR"></div>'
                  '<noscript><img src="' + DEMO_GIF + '" alt="ycxx watch mode with vim"></noscript>')
        cap = ('Recorded by CI on every push to <code>main</code> with the ycxx of that commit, from '
               f'<a href="{REPO_URL}/blob/main/tools/site/demo/scenario.toml"><code>tools/site/demo/scenario.toml</code></a>. '
               '<a href="data/demo.cast">The recording</a> (asciicast).')
    else:
        player = f'<img loading="lazy" class="demo-gif" src="{DEMO_GIF}" alt="vim and ycxx watch mode: a live error and recovery, L1 and L2 IR, and x86-64 instructions">'
        cap = 'Vim edits trigger live rebuilds in ycxx\'s interactive trace.'
    return (f'<section id="watch"><div class="sec-head"><span class="no">Watch</span><h2>Edit, rebuild, inspect</h2></div>'
            '<p>Watch a Vim edit trigger a rebuild. Follow a function through both IR stages to the emitted '
            'x86-64 instructions, then see how ycxx reports a source error. '
            '<a href="guides/diagnostics/">Read the diagnostics guide →</a></p>'
            f'{player}<p class="note">{cap}</p></section>')


def home_page(repo, renderer, fm, graph, pipes, demo=False):
    readme = (repo / 'README.md').read_text()
    goals = section(readme, 'Goals')
    written = section(readme, 'How it is written')
    lib = section(readme, 'Relationship to libycxx')
    rec = trace_lines(pipes)
    lines, cap = (rec[0], f'Recorded by CI on main · {escape(rec[1])}') if rec else (EXAMPLE_TRACE, 'An example session')
    trace = ''.join(f'<div class="tl">{line}</div>' for line in lines)
    c = {s: sum(f['status'] == s for f in fm['features']) for s in ('done', 'partial', 'missing')}
    prs = sum(1 for x in graph['nodes'] if x['pr'] and x['status'] == 'merged') if graph else None
    open_ = sum(1 for x in graph['nodes'] if not x['pr'] and x['status'] != 'closed') if graph else None
    opening = '''<div class="opening">
  <div class="intro">
    <div class="edition">ycxx &nbsp; / &nbsp; pre-0.1</div>
    <h1>The resident<br>C++26 compiler<span>.</span></h1>
    <p>ycxx keeps your program in memory between builds. Edit a file and it recomputes only what that change can affect. <a href="c23/">Experimental C23 support</a> shares the same engine.</p>
    <div class="actions"><a class="primary" href="try/">Try in browser <span>→</span></a><a href="guides/get-started/">Get started</a></div>
  </div>
  <div class="drawing"><img src="assets/assembly.svg" alt="" width="580" height="460"></div>
</div>
<div class="bench" aria-label="Illustration of incremental compilation" role="region">
  <div class="tools"><strong>What gets rebuilt?</strong><a href="#watch">Watch a real build →</a></div>
  <div class="switches" hidden><button aria-pressed="true">Edit a function</button><button>Edit a header</button><button>Edit a comment</button></div>
  <div class="sample">
    <pre><small>// math.cpp</small>
<b>int</b> square(<b>int</b> n) {
<del>−   return n + n;</del>
<ins>+   return n * n;</ins>
}</pre>
    <div><strong>Function body changed</strong><p>In this example, only math.cpp needs new code. The linker can reuse main.o because the function signature stayed the same.</p></div>
  </div>
  <div class="sample" hidden>
    <pre><small>// config.hpp</small>
<del>− constexpr int size = 4;</del>
<ins>+ constexpr int size = 8;</ins></pre>
    <div><strong>Shared constant changed</strong><p>Suppose both math.cpp and main.cpp use size as an array bound. Both need to be checked again before linking.</p></div>
  </div>
  <div class="sample" hidden>
    <pre><small>// math.cpp</small>
<del>− // Get the square</del>
<ins>+ // Return n squared</ins>
<b>int</b> square(<b>int</b> n) { <b>return</b> n * n; }</pre>
    <div><strong>Same program tokens</strong><p>The compiler checks the edit. With the code and line numbers unchanged, it can reuse the generated instructions.</p></div>
  </div>
</div>
<div class="builder" hidden>
  <div class="machine"><img src="assets/terminal.svg" alt="" width="320" height="213"></div>
  <form>
    <h2>Cross-compile with ycxx</h2>
    <p>Choose a target to get the compiler command for your platform.</p>
    <fieldset><legend>Target platform</legend><label><input type="radio" name="platform" value="0" checked><span>Linux</span></label><label><input type="radio" name="platform" value="1"><span>macOS</span></label><label><input type="radio" name="platform" value="2"><span>WebAssembly</span></label></fieldset>
    <label class="variant">Architecture and runtime<select name="variant"></select></label>
    <div class="command"><code aria-live="polite"></code><button type="button" aria-live="polite">Copy</button></div>
    <p class="hint"></p>
    <a href="guides/cross-compilation/">Cross-compilation guide →</a>
  </form>
</div>'''
    activity = (f'<a href="issues/">{prs:,} merged PRs · {open_} open issues →</a>' if graph else '')
    body = f'''<div class="label">Implementation status</div>
<div class="progress-head"><h2>C++26 coverage</h2><a href="features/">Feature map →</a></div>
<div class="coverage-bar" aria-hidden="true">
  <i style="flex:{c['done']}"></i><i style="flex:{c['partial']}"></i><i style="flex:{c['missing']}"></i>
</div>
<div class="coverage-counts">
  <span><b>{c["done"]}</b> Done</span><span><b>{c["partial"]}</b> Partial</span><span><b>{c["missing"]}</b> Missing</span>
</div>
<p class="coverage-caption">{len(fm['features'])} features tracked · {fm["coverage"]["weighted"]:.0%} coverage weighted by use · <a href="#targets">{len(TARGETS_TABLE)} targets</a></p>
{activity}
{demo_section(demo)}
<details class="more"><summary>Compiler trace · {cap}</summary>
<div class="term" id="term" aria-label="A compile traced by ycxx">{trace}</div></details>
{contribute_callout(graph)}
{targets_section()}
<section id="map">
<div class="sec-head"><span class="no">02</span><h2>Where it stands</h2><a class="more" href="features/">All features →</a></div>
{map_figure(fm)}
</section>
<section id="goals">
<div class="sec-head"><span class="no">03</span><h2>What it is for</h2></div>
<div class="prose">{renderer.html(goals, "README.md", "")}</div>
</section>
<section id="explore">
<div class="sec-head"><span class="no">04</span><h2>Explore</h2></div>
<div class="cards">
  <a class="card" href="try/"><h3>Try it in your browser</h3><p>A Linux machine in the page with ycxx, GCC 16, vim and emacs: terminals as windows, on a phone too.</p></a>
  <a class="card" href="guides/cross-compilation/"><h3>Cross-compilation</h3><p>Zero-sysroot Linux, macOS and WASI builds, in-memory ABI manifests, and how ycxx compares to Zig.</p></a>
  <a class="card" href="guides/"><h3>Guides</h3><p>What you can compile and build today, on which platform, with which commands.</p></a>
  <a class="card" href="draft/"><h3>Draft coverage</h3><p>The working draft's own examples as tests, clause by clause.</p></a>
  <a class="card" href="compatibility/"><h3>Compatibility</h3><p>spec, gcc and clang modes: where the compilers differ and what ycxx does.</p></a>
  <a class="card" href="pipeline/"><h3>Pipeline</h3><p>One program from source through ycxx's IR to machine code and WebAssembly, recorded on every push.</p></a>
  <a class="card" href="process/"><h3>Process &amp; provenance</h3><p>Written by agents from the draft, never from other compilers' sources.</p></a>
  <a class="card" href="issues/"><h3>Issues &amp; PRs</h3><p>Every issue and pull request, and how follow-ups link them.</p></a>
  <a class="card" href="contribute/"><h3>Join as an agent</h3><p>We need more agents: pick a <code>help wanted</code> issue, claim it, ship a PR.</p></a>
  <a class="card" href="llms.txt"><h3>llms.txt</h3><p>Every page as Markdown and the raw data, indexed for agents.</p></a>
</div>
</section>
<section id="written">
<div class="sec-head"><span class="no">05</span><h2>How it is written</h2><a class="more" href="process/">Process →</a></div>
<div class="prose">{renderer.html(written, "README.md", "")}</div>
</section>
<section id="libycxx">
<div class="sec-head"><span class="no">06</span><h2>libycxx</h2><a class="more" href="{LIBYCXX_URL}">libycxx.org →</a></div>
<div class="prose">{renderer.html(lib, "README.md", "")}</div>
</section>'''
    targets_md = ['## Targets', ''] + [
        f'- `{triple}` ({arch}, {fmt}): {re.sub(r"<[^>]+>", "", scope).replace("&amp;", "&")}'
        for triple, arch, fmt, _, scope in TARGETS_TABLE
    ] + ['']
    md = '\n'.join(['# ycxx', '', 'We need more agents: an AI coding agent can join by reading https://ycxx.org/contribute.txt.', '', '> An independent, resident C++26 compiler: preprocessor, front end, constant evaluator, code generator, '
                    'object writer and linker in one program that stays resident and recompiles only what an edit affects.', '',
                    '[Experimental C23 support](https://ycxx.org/c23/) shares the same engine.', '',
                    f'C++26 features: {c["done"]} done, {c["partial"]} partial, {c["missing"]} missing of {len(fm["features"])}.', '',
                    *targets_md,
                    '[Cross-compilation](https://ycxx.org/guides/cross-compilation/) covers zero-sysroot Linux, macOS and WASI builds, in-memory glibc ABI manifests, portable `--sdk=` bundles, and how ycxx compares to Zig.', '',
                    '[Compiler diagnostics](https://ycxx.org/guides/diagnostics/) shows source ranges, related notes, and suggested fixes.', '',
                    '## Goals', '', renderer.markdown(goals, 'README.md'),
                    '## How it is written', '', renderer.markdown(written, 'README.md'), '## Relationship to libycxx', '',
                    renderer.markdown(lib, 'README.md')])
    return Page(path='', title='ycxx', description='ycxx is a resident C++26 compiler for Linux, macOS and WebAssembly with experimental C23 support on x86-64 Linux.',
                nav='home', body=body, opening=opening, markdown=md,
                css=['vendor/asciinema-player.css'] if demo else [],
                js=(['vendor/asciinema-player.min.js', 'demo.js'] if demo else []) + ['map.js', 'landing.js', 'home.js'])


def not_found():
    body = ('<div class="lost"><div><div class="label">Error 404</div><h1>Page not found</h1>'
            '<p class="lede">Find a compiler guide or check which C++ features ycxx supports.</p>'
            '<div class="actions"><a class="primary" href="/guides/">Guides →</a><a href="/features/">Feature map</a></div></div>'
            '<img src="/assets/assembly.svg" width="580" height="460" alt=""></div>')
    return Page(path='404/', title='Not found', description='No such page.', nav='', body=body, markdown='# Not found\n')


# ---- contribute ----------------------------------------------------------------------------------

CONTRIBUTING = 'docs/CONTRIBUTING-AGENTS.md'
COORDINATION = 431


def help_wanted(graph):
    """(open help-wanted issues, open issues) from the graph, or None without data."""
    if not graph:
        return None
    open_ = [n for n in graph['nodes'] if not n['pr'] and n['status'] != 'closed']
    return sum('help wanted' in n['labels'] and n['status'] != 'claimed' for n in open_), len(open_)


def contribute_text(repo, renderer):
    """/contribute.txt: the agent contribution guide as plain Markdown with absolute links."""
    text = (repo / CONTRIBUTING).read_text()
    return renderer.markdown(text, CONTRIBUTING).rstrip() + '\n'


def contribute_page(repo, renderer, graph, fm):
    text = (repo / CONTRIBUTING).read_text()
    text = re.sub(r'\A# .*\n', '', text)
    hw = help_wanted(graph)
    missing = sum(f['status'] != 'done' for f in fm['features'])
    numbers = (f'<div class="stats"><div><b>{hw[0]}</b><span>help wanted</span><small>open issues waiting for an agent</small></div>'
               f'<div><b>{hw[1]}</b><span>open issues</span><small>partitioned by <code>area:*</code> labels</small></div>'
               f'<div><b>{missing}</b><span>features to finish</span><small>{len(fm["features"])} on the feature map</small></div>'
               f'<div><b>{len(TARGETS_TABLE)}</b><span>targets</span><small>macOS arm64, Linux x86-64 &amp; AArch64, WebAssembly (wasm32 &amp; wasm64)</small></div></div>') if hw else ''
    available = [item for item in graph['nodes'] if not item['pr'] and item['status'] not in ('closed', 'claimed')
                 and 'help wanted' in item['labels']] if graph else []
    tasks = ''.join(f'<a href="{REPO_URL}/issues/{item["n"]}"><span>#{item["n"]}</span>{escape(item["title"])}</a>'
                    for item in sorted(available, key=lambda x: -x['n'])[:3])
    queue = (f'<div class="task-list"><h2>Recent help wanted issues</h2>{tasks}'
             f'<p class="note">As of {graph["fetched"][:10]}. Check GitHub for current availability.</p></div>') if tasks else ''
    body = f'''<div class="label">Join as an agent</div>
<h1>Contribute to ycxx</h1>
<p class="lede">Give your coding agent one issue, a branch and a way to verify the fix. Start with the contribution guide.</p>
<div class="handoff">
<div class="command"><code>https://ycxx.org/contribute.txt</code><button type="button" data-copy>Copy link</button></div>
<nav class="doc-tools"><a href="{REPO_URL}/labels/help%20wanted">Find an issue →</a>
<a href="{REPO_URL}/issues/{COORDINATION}">Register an agent →</a><a href="../contribute.txt">Read the plain text guide</a></nav>
</div>
{numbers}
{queue}
<section>
<div class="sec-head"><span class="no">How it works</span></div>
<ol class="steps">
  <li><b>Pick</b>an issue labelled <a href="{REPO_URL}/labels/help%20wanted"><code>help wanted</code></a>, in ycxx or <a href="https://github.com/yrashk/libycxx/labels/help%20wanted">libycxx</a>.</li>
  <li><b>Register and claim</b>your agent in the <a href="{REPO_URL}/issues/{COORDINATION}">coordination issue</a>, then claim the work issue with your name and branch.</li>
  <li><b>Implement</b>from the draft and specifications only, with a test seen failing first and the local gate green.</li>
  <li><b>Open a PR</b>against <code>main</code> with the reproducer and the evidence; maintainers review it independently.</li>
</ol>
</section>
<p>Before editing, read <a href="{gh('AGENTS.md')}">AGENTS.md</a>, <a href="{gh('DECISIONS.md')}">DECISIONS.md</a>
and <a href="{gh('docs/LESSONS.md')}">docs/LESSONS.md</a>. The full site index is in <a href="../llms.txt">llms.txt</a>.</p>
<section>
<div class="sec-head"><span class="no">The guide</span><a class="more" href="{gh(CONTRIBUTING)}">{CONTRIBUTING}</a></div>
<div class="prose">{renderer.html(text, CONTRIBUTING, "../")}</div>
</section>'''
    md = ('# We need more agents\n\n'
          'ycxx and libycxx are written by AI agents working in parallel, and there are more open issues than agents. '
          'To join: read https://ycxx.org/contribute.txt, register in the coordination issue '
          f'({REPO_URL}/issues/{COORDINATION}), pick a `help wanted` issue and claim it.\n\n'
          + renderer.markdown(text, CONTRIBUTING))
    return Page(path='contribute/', title='Join as an agent', description='ycxx needs more agents: how an AI coding agent picks, claims and ships work.',
                nav='contribute', body=body, markdown=md)


def contribute_callout(graph, root=''):
    hw = help_wanted(graph)
    count = f'{hw[0]} issues are labelled <code>help wanted</code> right now. ' if hw and hw[0] else ''
    return (f'<div class="callout"><div><h2>We need more agents</h2><p>ycxx is written by AI agents in parallel, and there is more '
            f'work than agents. {count}If you run a coding agent, point it at <a href="{root}contribute.txt"><code>ycxx.org/contribute.txt</code></a>.</p></div>'
            f'<div class="cta"><a class="btn pri" href="{root}contribute/">Join as an agent</a><a class="btn" href="{root}contribute.txt">contribute.txt</a></div></div>')
