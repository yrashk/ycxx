"""The issue and pull-request graph (ycxx.org/issues/): every issue and PR, and the links between
them, fetched from GitHub's REST API with `gh api`.

A link is directed, from the item whose text names the other:
- `closes`: a closing keyword ("Fixes #12", "closes #12") in a PR's or issue's body;
- `sub`: GitHub's sub-issues, parent to child;
- `mention`: any other reference in a body or a comment. Follow-ups are recorded this way
  (DECISIONS §6.7: the source links to the issue a follow-up went to).

Only trusted authors' text reaches the site (DECISIONS §6.11): an issue or PR by an account not
in `.github/trusted-principals` is published as "external issue #N" without its title, and no
link is taken from its body or from any untrusted comment. An item or comment without a recorded
author (a cache from before authors were kept) counts as untrusted.

The page sizes a PR by the lines it changes and an issue by the text of its body and comments.
GitHub's list endpoints do not give a PR's size, so `pr_sizes` asks GraphQL for 100 PRs a call;
where GraphQL is unavailable it keeps the sizes an earlier build cached.
"""

import json
import pathlib
import re
import subprocess
import sys
from datetime import datetime, timezone

PRINCIPALS = pathlib.Path(__file__).resolve().parents[3] / '.github' / 'trusted-principals'

REF = re.compile(r'(?:(?<![\w/#])#|\byrashk/ycxx#|https://github\.com/yrashk/ycxx/(?:issues|pull)/)(\d{1,5})\b')
CLOSING = re.compile(r'\b(?:close[sd]?|fix(?:e[sd])?|resolve[sd]?)\s*:?\s+(?:yrashk/ycxx)?#(\d{1,5})\b', re.I)


def trusted_principals(path=PRINCIPALS):
    """The trusted logins, lower-cased (one per line, `#` comments)."""
    return {line.split('#', 1)[0].strip().lower() for line in path.read_text().splitlines()} - {''}


def gh(path):
    out = subprocess.run(['gh', 'api', path], check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def pages(path):
    """Every item of a paged REST list (`--paginate` can stop after the first page)."""
    sep = '&' if '?' in path else '?'
    n, out = 1, []
    while True:
        batch = gh(f'{path}{sep}per_page=100&page={n}')
        if not batch:
            return out
        out += batch
        n += 1


PR_SIZES = '''query($owner: String!, $name: String!, $after: String) {
  repository(owner: $owner, name: $name) {
    pullRequests(first: 100, after: $after) {
      pageInfo { hasNextPage endCursor }
      nodes { number additions deletions changedFiles }
    }
  }
}'''


def pr_sizes(repo, cached=None, rest_limit=200):
    """{number: [additions, deletions, changed files]} for every PR of `repo`. GraphQL gives 100 a
    call; where it fails, `cached` (an earlier build's sizes) is kept and the PRs it lacks are
    asked one by one over REST, newest first and at most `rest_limit` a build, so a token's hourly
    limit is never reached and the cache fills over a few builds. A merged or closed PR's size
    does not change, so a cached one is kept."""
    owner, name = repo.split('/')
    sizes, after = {}, None
    try:
        while True:
            cmd = ['gh', 'api', 'graphql', '-f', f'query={PR_SIZES}', '-F', f'owner={owner}', '-F', f'name={name}']
            if after:
                cmd += ['-F', f'after={after}']
            p = subprocess.run(cmd, capture_output=True, text=True)
            if p.returncode != 0:
                raise RuntimeError((p.stderr or p.stdout).strip()[:500])
            page = json.loads(p.stdout)
            if page.get('errors'):
                raise RuntimeError(json.dumps(page['errors'])[:500])
            prs = page['data']['repository']['pullRequests']
            for n in prs['nodes']:
                sizes[str(n['number'])] = [n['additions'], n['deletions'], n['changedFiles']]
            if not prs['pageInfo']['hasNextPage']:
                return sizes
            after = prs['pageInfo']['endCursor']
    except (RuntimeError, KeyError, TypeError, json.JSONDecodeError) as e:
        print(f'site: no PR sizes from GraphQL: {e}', file=sys.stderr)
    return None


def fill_pr_sizes(repo, numbers, cached, rest_limit=200):
    """The sizes of the PRs `numbers` that `cached` lacks, over REST, newest first, at most
    `rest_limit` of them; returns the cache with them added."""
    sizes = dict(cached or {})
    missing = sorted((n for n in numbers if str(n) not in sizes), reverse=True)[:rest_limit]
    for n in missing:
        p = subprocess.run(['gh', 'api', f'repos/{repo}/pulls/{n}', '--jq', '[.additions, .deletions, .changed_files]'],
                           capture_output=True, text=True)
        if p.returncode == 0:
            sizes[str(n)] = json.loads(p.stdout)
    print(f'site: PR sizes over REST: {len(missing)} fetched, {len(sizes)} known', file=sys.stderr)
    return sizes


def fetch(repo, cached_sizes=None):
    """The raw items, comments, sub-issue lists and PR sizes of `repo`, as tools/site/build caches them."""
    items = pages(f'repos/{repo}/issues?state=all')
    comments = pages(f'repos/{repo}/issues/comments?sort=created&direction=asc')
    subs = {}
    for i in items:
        if (i.get('sub_issues_summary') or {}).get('total'):
            subs[i['number']] = [s['number'] for s in pages(f'repos/{repo}/issues/{i["number"]}/sub_issues')]
    keep_item = ('number', 'title', 'state', 'state_reason', 'created_at', 'closed_at', 'comments', 'body')
    def author(x):
        return (x.get('user') or {}).get('login') or ''

    return {
        'fetched': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
        'repo': repo,
        'items': [{**{k: i.get(k) for k in keep_item}, 'author': author(i),
                   'labels': [l['name'] for l in i['labels']],
                   'milestone': (i.get('milestone') or {}).get('title', ''),
                   'pr': 'pull_request' in i,
                   'merged_at': (i.get('pull_request') or {}).get('merged_at')} for i in items],
        'comments': [{'issue': int(c['issue_url'].rsplit('/', 1)[1]), 'author': author(c),
                      'body': c.get('body') or ''} for c in comments],
        'subs': {str(k): v for k, v in subs.items()},
        'pr_sizes': (pr_sizes(repo) or
                     fill_pr_sizes(repo, [i['number'] for i in items if 'pull_request' in i], cached_sizes)),
    }


def status_of(i):
    labels = i['labels']
    if i['pr']:
        return 'merged' if i['merged_at'] else ('closed' if i['state'] == 'closed' else 'pr-open')
    if i['state'] == 'closed':
        return 'closed'
    for s in ('blocked', 'needs-decision', 'claimed'):
        if f'status:{s}' in labels:
            return s
    return 'open'


def graph(raw, trusted=None):
    """The site's data/issues.json: nodes and directed, typed links, from trusted text only."""
    trusted = trusted_principals() if trusted is None else trusted

    def is_trusted(x):
        return (x.get('author') or '').lower() in trusted

    items = {i['number']: i for i in raw['items']}
    edges = {}

    def link(a, b, kind):
        if a == b or b not in items:
            return
        rank = {'mention': 0, 'closes': 1, 'sub': 2}
        if rank[kind] > rank.get(edges.get((a, b)), -1):
            edges[(a, b)] = kind

    for n, i in items.items():
        body = (i.get('body') or '') if is_trusted(i) else ''
        closes = {int(x) for x in CLOSING.findall(body)}
        for r in {int(x) for x in REF.findall(body)}:
            link(n, r, 'closes' if r in closes else 'mention')
    for c in raw['comments']:
        if c['issue'] in items and is_trusted(c):
            for r in {int(x) for x in REF.findall(c['body'])}:
                link(c['issue'], r, 'mention')
    for parent, children in raw['subs'].items():
        for ch in children:
            link(int(parent), ch, 'sub')

    # An item's text: its body and every comment on it, in characters.
    text = {n: len(i.get('body') or '') for n, i in items.items()}
    for c in raw['comments']:
        if c['issue'] in text:
            text[c['issue']] += len(c['body'])
    sizes = raw.get('pr_sizes', {})

    nodes = []
    for n, i in sorted(items.items()):
        nodes.append({
            'n': n, 'pr': i['pr'], 'status': status_of(i), 'external': not is_trusted(i),
            'title': i['title'] if is_trusted(i) else f'external {"PR" if i["pr"] else "issue"} #{n}',
            'areas': [l[5:] for l in i['labels'] if l.startswith('area:')],
            'kind': next((l[5:] for l in i['labels'] if l.startswith('kind:')), ''),
            'labels': i['labels'], 'milestone': i['milestone'],
            'created': (i['created_at'] or '')[:10], 'closed': (i['closed_at'] or '')[:10],
            'merged': (i['merged_at'] or '')[:10], 'comments': i['comments'], 'text': text[n],
        })
        if i['pr'] and str(n) in sizes:
            nodes[-1]['lines'] = sizes[str(n)][:2]   # [added, deleted]
            nodes[-1]['files'] = sizes[str(n)][2]
    # A PR without area labels takes those of the issues it closes, for coloring by area.
    by = {x['n']: x for x in nodes}
    for (a, b), kind in edges.items():
        if kind == 'closes' and by[a]['pr'] and not by[a]['areas'] and not by[b]['pr']:
            by[a]['areas'] = list(by[b]['areas'])
            by[a]['milestone'] = by[a]['milestone'] or by[b]['milestone']
    return {
        'fetched': raw['fetched'], 'repo': raw['repo'],
        'link_kinds': {'closes': 'a closing keyword in the source\'s body',
                       'sub': 'the target is a sub-issue of the source',
                       'mention': 'the source\'s body or one of its comments names the target'},
        'nodes': nodes,
        'edges': [[a, b, k] for (a, b), k in sorted(edges.items())],
    }


def counts(g):
    """Headline numbers for the home page."""
    c = {'issues_open': 0, 'issues_closed': 0, 'prs_merged': 0, 'prs_open': 0}
    for x in g['nodes']:
        if x['pr']:
            c['prs_merged' if x['status'] == 'merged' else 'prs_open'] += x['status'] in ('merged', 'pr-open')
        else:
            c['issues_closed' if x['status'] == 'closed' else 'issues_open'] += 1
    return c
