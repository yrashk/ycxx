"""The proposals page (ycxx.org/proposals/): the WG21 papers ycxx and libycxx implement or track
ahead of the working draft, built from where they are already recorded.

- Implemented language proposals: `src/proposals/proposals.cppm`'s `proposal` enumeration. Each
  enumerator's comment names the paper, its title and date, and what is implemented; the
  enumerator is the `-fproposal=` name.
- Tracked language proposals: ycxx's issues labelled `proposal`, one per paper, under the survey
  #1937. Each issue's body has a two-column table (papers, WG21 stage, target, impact, usefulness,
  effort, status), which this module reads.
- Tracked library proposals: libycxx's issues labelled `proposal`, under the survey
  yrashk/libycxx#83, in the same form. `fetch_library` reads them with `gh api`, and the site
  build caches them with ycxx's issues.

Only trusted authors' issues are published (DECISIONS §6.11, `.github/trusted-principals`).
"""

import re
from html import escape

from .layout import Page, REPO_URL
from .issues import pages as gh_pages, trusted_principals
from .md import inline

LIBRARY_REPO = 'yrashk/libycxx'
LIBRARY_URL = f'https://github.com/{LIBRARY_REPO}'

# The WG21 stages, furthest along first, as the issues' "WG21 stage" rows name them.
STAGES = [
    ('adopted', 'Adopted into the C++29 working draft', ('adopted',)),
    ('cwg', 'In wording review (CWG, LWG)', ('cwg', 'lwg')),
    ('design', 'In design review (EWG, LEWG)', ('ewg design', 'lewg design')),
    ('early', 'In a study group or early LEWG', ('study group', 'early')),
    ('part', 'Library parts of language proposals', ('library part',)),
    ('other', 'Other', ()),
]
SCALE = {'H': 'high', 'M': 'medium', 'L': 'low'}


def fetch_library(repo=LIBRARY_REPO):
    """libycxx's proposal issues, as the site build caches them."""
    return [{'number': i['number'], 'title': i['title'], 'state': i['state'], 'state_reason': i.get('state_reason'),
             'body': i.get('body') or '', 'author': (i.get('user') or {}).get('login') or '',
             'labels': [l['name'] for l in i['labels']]}
            for i in gh_pages(f'repos/{repo}/issues?labels=proposal&state=all') if 'pull_request' not in i]


def implemented(repo):
    """[(paper, title, date, what, flag)] from the `proposal` enumeration's comments."""
    text = (repo / 'src/proposals/proposals.cppm').read_text()
    body = re.search(r'enum class proposal\b[^{]*\{(.*?)\};', text, re.S)
    out = []
    if body:
        for m in re.finditer(r'((?:\s*//[^\n]*\n)+)\s*(\w+),', body.group(1)):
            comment = ' '.join(l.strip()[2:].strip() for l in m.group(1).strip().splitlines())
            head = re.match(r'(P\d+R\d+), "(.+?)" \(([\d-]+)\):\s*(.*)', comment)
            if head:
                out.append((head.group(1), head.group(2), head.group(3), head.group(4), m.group(2)))
    return out


def table(body):
    """The issue's two-column `| key | value |` table, keys lower-cased."""
    rows = {}
    for line in body.splitlines():
        m = re.match(r'\|\s*([^|]+?)\s*\|\s*(.*?)\s*\|\s*$', line)
        if m and m.group(1) and not set(m.group(1)) <= set('-: '):
            rows[m.group(1).lower()] = m.group(2)
    return rows


def entry(item, project):
    """One tracked proposal from its issue, or None when the issue is not one."""
    title = re.match(r'Proposal ((?:P\d+R\d+)(?:\s*\+\s*P\d+R\d+)*):\s*(.+)', item['title'])
    if not title:
        return None
    rows = table(item.get('body') or '')
    papers = re.findall(r'\[(P\d+R\d+)\]\((https://[^)\s]+)\)(?:\s*\(([\d-]+)\))?', rows.get('papers (latest revision observed)', ''))
    if not papers:
        papers = [(p, f'https://wg21.link/{p.lower()}', '') for p in re.findall(r'P\d+R\d+', title.group(1))]
    status = rows.get(f'{project} status', rows.get('ycxx status', rows.get('libycxx status', 'not started'))) or 'not started'
    if item['state'] == 'closed':
        status = 'complete' if item.get('state_reason') == 'completed' else 'not planned'
    elif 'status:claimed' in item.get('labels', []):
        status = 'in progress'
    stage_text = rows.get('wg21 stage', '')
    stage = next((key for key, _, words in STAGES if any(w in stage_text.lower() for w in words)), 'other')
    return {'number': item['number'], 'what': title.group(2), 'papers': papers, 'stage': stage, 'stage_text': stage_text,
            'target': rows.get('target', ''), 'impact': rows.get('impact', ''), 'usefulness': rows.get('usefulness', ''),
            'effort': rows.get('effort', ''), 'status': status.strip().lower()}


def entries(items, project):
    trusted = trusted_principals()
    out = [e for i in items if 'proposal' in i.get('labels', []) and (i.get('author') or '').lower() in trusted
           for e in [entry(i, project)] if e]
    return sorted(out, key=lambda e: e['number'])


def status_class(s):
    return {'complete': 'supported', 'in progress': 'partial', 'partial': 'partial', 'not planned': 'unavailable'}.get(s, '')


def rows_html(es, issue_url):
    def papers(e):
        return '<br>'.join(f'<a href="{escape(url)}">{escape(p)}</a>' + (f' <span class="pp-date">{escape(d)}</span>' if d else '')
                           for p, url, d in e['papers'])

    def scale(v):
        return f'<span title="{escape(SCALE.get(v, v))}">{escape(v)}</span>' if v else '—'

    def effort(v):
        size, _, after = v.partition(',')
        return (escape(size.strip()) or '—') + (f'<small>{escape(after.strip())}</small>' if after.strip() else '')

    def target(v):
        main, _, rest = v.partition(' (')
        return (escape(main) or '—') + (f'<small>{escape(rest.rstrip(")"))}</small>' if rest else '')
    return ''.join(
        f'<tr><td class="pp-paper">{papers(e)}</td><td class="pp-what">{inline(e["what"])}</td><td class="pp-c">{target(e["target"])}</td>'
        f'<td class="pp-c">{scale(e["impact"])}</td><td class="pp-c">{scale(e["usefulness"])}</td>'
        f'<td class="pp-c">{effort(e["effort"])}</td>'
        f'<td><span class="ms {status_class(e["status"])}">{escape(e["status"])}</span></td>'
        f'<td class="num"><a href="{issue_url}/{e["number"]}">#{e["number"]}</a></td></tr>' for e in es)


def section_html(title, es, issue_url, anchor):
    if not es:
        return ''
    head = ('<tr><th>Paper</th><th>What</th><th>Target</th><th class="pp-c" title="How much code it changes">Impact</th>'
            '<th class="pp-c" title="How much users gain from having it early">Use</th>'
            '<th class="pp-c" title="S days, M 1–2 weeks, L weeks, XL months">Effort</th><th>Status</th><th class="num">Issue</th></tr>')
    return (f'<h3 id="{anchor}">{escape(title)} <span class="pp-n">{len(es)}</span></h3>'
            f'<div class="table-wrap"><table class="data pp"><thead>{head}</thead><tbody>{rows_html(es, issue_url)}</tbody></table></div>')


def by_stage(es, issue_url, prefix):
    return ''.join(section_html(title, [e for e in es if e['stage'] == key], issue_url, f'{prefix}-{key}') for key, title, _ in STAGES)


def markdown_rows(es, repo_ref):
    lines = ['| Paper | What | Stage | Target | Impact | Usefulness | Effort | Status | Issue |', '|---|---|---|---|---|---|---|---|---|']
    for e in es:
        papers = ', '.join(f'[{p}]({u})' for p, u, _ in e['papers'])
        lines.append(f'| {papers} | {e["what"]} | {e["stage_text"]} | {e["target"]} | {e["impact"]} | {e["usefulness"]} | '
                     f'{e["effort"]} | {e["status"]} | {repo_ref}#{e["number"]} |')
    return '\n'.join(lines)


def page(repo, raw):
    done = implemented(repo)
    language = entries(raw['items'], 'ycxx') if raw else []
    library = entries(raw.get('library_proposals') or [], 'libycxx') if raw else []
    have_library = bool(raw and 'library_proposals' in raw)
    adopted = sum(e['stage'] == 'adopted' for e in language + library)
    lib_issues = f'{LIBRARY_URL}/issues'

    impl = ''.join(
        f'<tr><td class="pp-paper"><a href="https://wg21.link/{p.lower()}">{escape(p)}</a> <span class="pp-date">{escape(d)}</span></td>'
        f'<td class="pp-what">{inline(t)}</td><td class="pp-what">{inline(w)}</td><td><code class="pp-flag">-fproposal={escape(flag)}</code></td></tr>' for p, t, d, w, flag in done)
    impl_html = ('<div class="table-wrap"><table class="data pp"><thead><tr><th>Paper</th><th>Title</th><th>What ycxx implements</th>'
                 f'<th>Enable with</th></tr></thead><tbody>{impl}</tbody></table></div>') if done else '<p>None yet.</p>'

    if raw:
        lang_html = by_stage(language, f'{REPO_URL}/issues', 'lang')
    else:
        lang_html = (f'<div class="unavailable">This build has no issue data (tools/site/build ran without <code>--fetch</code>). '
                     f'The proposals are the <a href="{REPO_URL}/issues?q=label%3Aproposal">issues labelled proposal</a>.</div>')
    if have_library:
        lib_html = by_stage(library, lib_issues, 'lib')
    else:
        lib_html = (f'<div class="unavailable">This build has no libycxx issue data. The library proposals are libycxx\'s '
                    f'<a href="{lib_issues}?q=label%3Aproposal">issues labelled proposal</a>.</div>')

    stats = (f'<div class="stats"><div><b>{len(done)}</b><span>implemented</span><small>behind <code>-fproposal=</code></small></div>'
             f'<div><b>{len(language) if raw else "—"}</b><span>language papers tracked</span><small>survey <a href="{REPO_URL}/issues/1937">#1937</a></small></div>'
             f'<div><b>{len(library) if have_library else "—"}</b><span>library papers tracked</span><small>survey <a href="{lib_issues}/83">libycxx#83</a></small></div>'
             f'<div><b>{adopted if raw else "—"}</b><span>adopted for C++29</span><small>in the working draft, language and library</small></div></div>')

    body = f'''<div class="pp-page"><div class="label">Proposals</div>
<h1>C++29, ahead of the draft</h1>
<p class="lede">WG21 papers ycxx and libycxx implement before the draft has them, and every paper we track.</p>
{stats}
<div class="paper-search" hidden>
  <div class="lookup"><input type="search" placeholder="Find a paper, feature or issue" aria-label="Search proposals"><output></output></div>
  <div class="paper-results"></div>
</div>
<nav class="paper-links" aria-label="Jump to proposals">
<a href="#implemented">Implemented ↓</a><a href="#language">Language papers ↓</a><a href="#library">Library papers ↓</a>
</nav>
<h2 id="implemented">Implemented</h2>
<p>Opt in per translation unit with <code>-fproposal=&lt;paper&gt;</code>. <code>ycxx rewrite</code> lowers the code to C++26 for other compilers.</p>
{impl_html}
<h2 id="language">Language proposals</h2>
<p>One issue per paper, from the survey <a href="{REPO_URL}/issues/1937">#1937</a>. Effort: S days, M 1–2 weeks, L weeks, XL months.</p>
{lang_html}
<h2 id="library">Library proposals</h2>
<p>Opt in with <code>-fproposal=&lt;paper&gt;</code> or <code>YCXX_PROPOSAL_&lt;paper&gt;</code>. One issue per paper, from the survey <a href="{lib_issues}/83">libycxx#83</a>.</p>
{lib_html}</div>'''

    md = ['# C++29, ahead of the draft', '',
          'WG21 papers ycxx and libycxx implement before the draft has them, and every paper we track.', '',
          '## Implemented', '']
    md += [f'- {p} "{t}" ({d}): {w} Enable with `-fproposal={flag}`.' for p, t, d, w, flag in done] or ['None yet.']
    md += ['', '## Language proposals (survey yrashk/ycxx#1937)', '',
           markdown_rows(language, 'yrashk/ycxx') if raw else 'No issue data in this build.', '',
           '## Library proposals (survey yrashk/libycxx#83)', '',
           markdown_rows(library, 'yrashk/libycxx') if have_library else 'No libycxx issue data in this build.']
    return Page(path='proposals/', title='Proposals', nav='proposals',
                description='The WG21 proposals ycxx and libycxx implement ahead of the working draft, and every paper they track.',
                body=body, js=['papers.js'], markdown='\n'.join(md) + '\n')
