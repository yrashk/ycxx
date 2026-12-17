#!/usr/bin/env python3
"""Check the C23 publication against the first native C build on main (#3428), offline."""

from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sitegen import c23  # noqa: E402


revision = '4dbf7fe7e3328a628182b210270016ee83893e56'
checkout = 'a' * 40
page, data = c23.page(checkout)
assert (page.path, page.nav) == ('c23/', 'c23')
assert json.loads(json.dumps(data)) == data
assert data['revision'] == revision and data['checkout'] == checkout

jobs = 'https://github.com/yrashk/ycxx/actions/runs/50001724966/job/'
assert data['hosts'] == {
    'linux-x86_64': [jobs + '154129394852'],
    'linux-arm64': [jobs + '154129395118'],
    'darwin-arm64': [jobs + '154142733222', jobs + '154142733229'],
}, data['hosts']

# The two macOS shards together give the same 59 distinct regular driver
# results as each Linux host. Preserve the exact names even on a checkout
# that adds more cases, and keep separately run native tests out of this set.
cases = data['cases']
assert len({case['name'] for case in cases}) == len(cases) == 59
counts = Counter((case['stage'], case['outcome']) for case in cases)
assert counts == {('preprocess', 'PASS'): 13, ('syntax', 'UNSUPPORTED'): 31, ('run', 'UNSUPPORTED'): 15}, counts
rows = sorted(f"{case['outcome']} {case['name']}" for case in cases)
assert sha256('\n'.join(rows).encode()).hexdigest() == '2fe30c1b1f752f47e28bd0312682e677cfe7770eede72ce21ede6febf5d42494'

for text in (page.body, page.markdown):
    for name in ('unit.pipeline_c23_address_call', 'unit.linux_c23_native', 'unit.linux_c23_peers'):
        assert name in text, name

for case in cases:
    name = case['name']
    assert (case['stage'] == 'run') == name.endswith('.run.c'), name
    source = f'/blob/{revision}/tests/{name}'
    assert source in page.body and source in page.markdown, name

assert 'data/c23-coverage.json' in page.body
assert 'guides/c23/' in page.body
print('site C23 evidence: ok')
