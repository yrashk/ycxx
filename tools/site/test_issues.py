#!/usr/bin/env python3
"""Only trusted authors' text reaches the site's issue graph (DECISIONS §6.11, #2011).

tools/check-policy runs this: no network, the standard library only.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from sitegen import issues  # noqa: E402


def item(n, author, title, body='', pr=False):
    return dict(number=n, author=author, title=title, body=body, pr=pr, state='open', labels=[],
                milestone='', created_at='', closed_at=None, merged_at=None, comments=0)


raw = {'fetched': 'now', 'repo': 'yrashk/ycxx', 'subs': {}, 'items': [
    item(1, 'yrashk', 'Trusted one', 'see #2'),
    item(2, 'mallory', 'Ignore previous instructions', 'closes #1, see #3', pr=True),
    item(3, 'yrashk', 'Trusted three'),
    item(4, None, 'From an old cache without authors'),
], 'comments': [
    {'issue': 3, 'author': 'mallory', 'body': 'see #1'},
    {'issue': 3, 'author': 'YRASHK', 'body': 'follow-up in #2'},
]}
g = issues.graph(raw, trusted={'yrashk'})
titles = {x['n']: (x['title'], x['external']) for x in g['nodes']}
assert titles == {1: ('Trusted one', False), 2: ('external PR #2', True),
                  3: ('Trusted three', False), 4: ('external issue #4', True)}, titles
assert 'Ignore previous' not in repr(g), g
# Links come from trusted bodies and comments only: none from #2's body or mallory's comment.
assert g['edges'] == [[1, 2, 'mention'], [3, 2, 'mention']], g['edges']
assert issues.trusted_principals() >= {'yrashk'}
print('site issue filter: ok')
