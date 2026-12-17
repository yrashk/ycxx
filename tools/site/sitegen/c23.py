"""Revision-scoped C23 results (#3428), independent of the C++ feature map."""

import tomllib
from collections import Counter
from html import escape
from pathlib import Path
from urllib.parse import quote

from .layout import Page, REPO_URL, SITE_URL

HOSTS = {'linux-x86_64': 'Linux x86-64', 'linux-arm64': 'Linux Arm64', 'darwin-arm64': 'macOS Arm64'}
NATIVE = [
    ('unit.pipeline_c23_address_call', 'unit/pipeline/c23_address_call_test.cpp',
     'Passing a local address, editing the initializer, diagnosing a bad argument and restoring the source.'),
    ('unit.linux_c23_native', 'daemon/c23_native_activation.py',
     'Cold and resident C and mixed C/C++ executables in spec, gcc and clang modes, including header edits and recovery.'),
    ('unit.linux_c23_peers', 'daemon/c23_native_peers.py',
     'Calling across object files in both directions, including a seventh integer argument and a callback.'),
]


def page(checkout):
    snapshot = tomllib.loads((Path(__file__).resolve().parents[1] / 'c23.toml').read_text())
    rev = snapshot['revision']
    run = f'{REPO_URL}/actions/runs/{snapshot["run"]}'
    source = f'{REPO_URL}/blob/{rev}/tests/'
    hosts = {host: [f'{run}/job/{job}' for job in jobs] for host, jobs in snapshot['hosts'].items()}
    title = 'Experimental C23 results'
    description = 'Native C and mixed C/C++ checks on x86-64 Linux and the named C23 corpus results by stage.'
    date = snapshot['date']
    html = [f'<div class="label">Language support · C</div><h1>{title}</h1>',
            '<p class="lede">Build a small C program or call between C and C++ on x86-64 Linux.</p>',
            '<nav class="doc-tools"><a href="../guides/c23/">Compile an example →</a>'
            '<a href="#corpus">Browse cases</a><a href="../data/c23-coverage.json">JSON</a></nav>',
            f'<p class="note">First native build · {date} UTC · compiler '
            f'<a href="{REPO_URL}/commit/{rev}"><code>{rev[:12]}</code></a> · '
            f'site <code>{escape(checkout[:12])}</code></p><div class="prose">']
    md = [f'# {title}', description, f'[Compile an example]({SITE_URL}guides/c23/) · '
          f'[JSON]({SITE_URL}data/c23-coverage.json)',
          f'First native build · {date} UTC · compiler [{rev}]({REPO_URL}/commit/{rev}) · site `{checkout}`']

    def heading(text, anchor):
        html.append(f'<h2 id="{anchor}">{text}</h2>')
        md.append('## ' + text)

    def paragraph(text):
        html.append(f'<p>{escape(text)}</p>')
        md.append(text)

    heading('Native checks on x86-64 Linux', 'native')
    paragraph('Three focused tests passed outside the regular corpus. Native execution on other targets, '
              'the full hosted library and freestanding support remain unmeasured here.')
    html.append('<ul>')
    for name, path, note in NATIVE:
        html.append(f'<li><a href="{source}{path}"><code>{name}</code></a> · {escape(note)}</li>')
        md.append(f'[`{name}`]({source}{path}) · {note}')
    html.append('</ul>')

    heading('Regular C23 corpus', 'corpus')
    cases = []
    groups = []
    for group in snapshot['group']:
        links, lines = [], []
        for name in group['cases']:
            url = source + quote(name)
            cases.append(dict(name=name, outcome=group['outcome'], stage=group['stage']))
            links.append(f'<li><a href="{url}"><code>{escape(name)}</code></a></li>')
            lines.append(f'- [`{name}`]({url})')
        groups.append((f'{group["title"]} · {len(links)} {group["outcome"]}', links, lines))

    counts = Counter(case['outcome'] for case in cases)
    paragraph(f'Each host reported the same {len(cases)} cases. {counts["PASS"]} preprocessing tests passed. '
              f'The driver marked {counts["UNSUPPORTED"]} cases unsupported and did not invoke the compiler for them. '
              'These historical counts describe the first native build. They exclude later additions and give '
              'no breakdown by compatibility profile or cold versus resident execution.')
    for label, links, lines in groups:
        html.append(f'<details class="case-program"><summary>{escape(label)}</summary><ul>{"".join(links)}</ul></details>')
        md.extend(['### ' + label, '\n'.join(lines)])
    heading('CI evidence', 'evidence')
    paragraph('The x86-64 Linux log includes the native checks. Expand each group above for links to the tested sources.')
    for host, urls in hosts.items():
        for i, url in enumerate(urls, 1):
            label = HOSTS[host] + (f' · shard {i}' if len(urls) > 1 else '')
            html.append(f'<p><a href="{url}">{label}</a></p>')
            md.append(f'[{label}]({url})')
    html.append('</div>')
    data = dict(checkout=checkout, revision=rev, date=date, hosts=hosts, cases=cases,
                native=[dict(name=n, source=source + path, outcome='PASS', host='linux-x86_64', check=note)
                        for n, path, note in NATIVE])
    return Page('c23/', title, description, 'c23', '\n'.join(html), '\n\n'.join(md)), data
