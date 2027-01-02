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


def clause_map(checkout, current):
    # The inventory includes directories and unit inputs. Only exact standalone
    # case names can join to the normal driver observations at this checkout.
    path = Path(__file__).resolve().parents[3] / 'docs/c23-clauses.toml'
    inventory = tomllib.loads(path.read_text())
    reference = inventory['reference']
    clauses = [dict(id=c['id'], title=c['title'],
                    tests=sorted({'own/c23/' + t for t in c.get('tests', [])}))
               for c in inventory['clauses']]
    names = sorted({name for c in clauses for name in c['tests']})
    results = current['results'] if current and current['revision'] == checkout else {}

    def outcomes(name):
        return {host: results.get(host, {}).get(name, 'UNMEASURED') for host in HOSTS}

    examples = sorted({name for host in HOSTS for name in results.get(host, {})
                       if name.startswith('wg14/c23/')})
    return dict(revision=checkout, draft=reference['public_draft'],
                reconciliation=reference['published_reconciliation'], clauses=clauses,
                cases={name: outcomes(name) for name in names},
                wg14={name: outcomes(name) for name in examples})


def render_clauses(mapping, html, md):
    cases = mapping['cases']
    clauses = mapping['clauses']
    count = sum(bool(c['tests']) for c in clauses)
    intro = (f"{mapping['draft']} · {count} of {len(clauses)} inventory entries have mapped fixtures. "
             f"{len(cases)} distinct YCXX fixtures can appear under several clauses. "
             f"Reconciliation with ISO/IEC 9899:2024 is {mapping['reconciliation']}. "
             "Mapped fixtures alone cannot establish conformance. UNMEASURED means there is no matching "
             "regular result at this revision, including for directories and unit inputs. "
             "UNSUPPORTED means the driver skipped the check.")
    html.append(f'<p>{escape(intro)}</p>')
    md.append(intro)
    columns = ''.join(f'<th>{host}</th>' for host in HOSTS.values())
    header = '<table><thead><tr><th>Stage</th>' + columns + '</tr></thead><tbody>'
    stages = {'.pp.c': 'Preprocess', '.accept.c': 'Accept', '.reject.c': 'Reject', '.run.c': 'Run'}
    for title, rows in [('Mapped YCXX fixtures', cases), ('WG14 observed cases', mapping['wg14'])]:
        label = f'{title} · {len(rows)}'
        html.append(f'<h3>{label}</h3>')
        md.append('### ' + label)
        if not rows:
            html.append('<p>No current observations.</p>')
            md.append('No current observations.')
            continue
        by_stage = {}
        for name, observations in rows.items():
            stage = next((s for suffix, s in stages.items() if name.endswith(suffix)), 'Other inputs')
            by_stage.setdefault(stage, []).append(observations)
        html.append(header)
        table = ['| Stage | ' + ' | '.join(HOSTS.values()) + ' |', '|---|---|---|---|']
        for stage, entries in by_stage.items():
            cells = []
            for host in HOSTS:
                totals = Counter(entry[host] for entry in entries)
                cells.append(', '.join(f'{n} {code}' for code, n in sorted(totals.items())))
            html.append(f'<tr><th>{stage}</th>' + ''.join(f'<td>{escape(c)}</td>' for c in cells) + '</tr>')
            table.append(f'| {stage} | ' + ' | '.join(cells) + ' |')
        html.append('</tbody></table>')
        md.append('\n'.join(table))

    revision = mapping['revision']
    md.append('### Mapped fixtures by clause')
    for clause in clauses:
        tests = clause['tests']
        label = f"{clause['id']} {clause['title']} · {len(tests)}"
        md.append(f"- [{label}]({SITE_URL}c23/#clause-{clause['id']})")
        anchor = f'clause-{escape(clause["id"])}'
        if not tests:
            html.append(f'<p id="{anchor}">{escape(label)}</p>')
            continue
        html.append(f'<details class="case-program" id="{anchor}"><summary>{escape(label)}</summary>')
        html.append('<table><thead><tr><th>Fixture</th>' + columns + '</tr></thead><tbody>')
        for name in tests:
            kind = 'blob' if Path(name).suffix else 'tree'
            url = f'{REPO_URL}/{kind}/{revision}/tests/{quote(name)}'
            cells = ''.join(f'<td>{escape(cases[name][host])}</td>' for host in HOSTS)
            html.append(f'<tr><td><a href="{url}"><code>{escape(name[8:])}</code></a></td>{cells}</tr>')
        html.append('</tbody></table></details>')


def page(checkout, current=None):
    if current is not None and current['revision'] != checkout:
        current = None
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
            '<a href="#clauses">Feature map</a><a href="#current">Browse cases</a><a href="../data/c23-coverage.json">JSON</a></nav>',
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

    mapping = clause_map(checkout, current)
    heading('C23 feature map by clause', 'clauses')
    render_clauses(mapping, html, md)
    heading('Regular corpus at this checkout', 'current')
    if current is None:
        paragraph('Complete verified reports are unavailable for this site revision. The first native build below '
                  'has its own dated results.')
    else:
        url = f'{REPO_URL}/actions/runs/{current["run"]}'
        label = f'CI run {current["run"]} · {current["date"]}'
        html.append(f'<p><a href="{url}">{escape(label)}</a></p>')
        md.append(f'[{label}]({url})')
        results = current['results']
        names = sorted(results['linux-x86_64'])
        paragraph(f'Each host reported all {len(names)} standalone C23 cases at {checkout[:12]}. '
                  'UNSUPPORTED means the driver could not run that check. The reports give no separate '
                  'measurements by compatibility profile or cold versus resident execution.')
        stages = [('pp', 'Preprocessing'), ('accept', 'Syntax · valid programs'),
                  ('reject', 'Syntax · diagnostics'), ('run', 'Execution')]
        for suffix, stage in stages:
            tests = [name for name in names if name.endswith(f'.{suffix}.c')]
            if not tests:
                continue
            title_line = f'{stage} · {len(tests)} cases'
            html.append(f'<details class="case-program"><summary>{title_line}</summary>')
            md.append('### ' + title_line)
            for host, host_name in HOSTS.items():
                totals = Counter(results[host][name] for name in tests)
                counts = ', '.join(f'{count} {code}' for code, count in sorted(totals.items()))
                paragraph(f'{host_name} · {counts}')
            html.append('<table><thead><tr><th>Case</th>' +
                        ''.join(f'<th>{name}</th>' for name in HOSTS.values()) + '</tr></thead><tbody>')
            table = ['| Case | ' + ' | '.join(HOSTS.values()) + ' |', '|---|---|---|---|']
            for name in tests:
                url = f'{REPO_URL}/blob/{checkout}/tests/{quote(name)}'
                codes = [results[host][name] for host in HOSTS]
                html.append(f'<tr><td><a href="{url}"><code>{escape(name)}</code></a></td>' +
                            ''.join(f'<td>{code}</td>' for code in codes) + '</tr>')
                table.append(f'| [`{name}`]({url}) | ' + ' | '.join(codes) + ' |')
            html.append('</tbody></table></details>')
            md.append('\n'.join(table))
    heading('C23 profiles on Linux x86-64', 'profiles')
    gate = current.get('gate') if current else None
    if gate:
        paragraph('Each row covers the same inventory as a separate run. A case selected for another profile '
                  'is excluded. A known failure still counts as a failure when the CI check passes.')
        labels = ('Profile', 'Execution', 'Passed', 'Failed', 'Excluded', 'Inventory')
        html.append('<table><thead><tr>' + ''.join(f'<th>{s}</th>' for s in labels) + '</tr></thead><tbody>')
        table = ['| ' + ' | '.join(labels) + ' |', '|' + ' --- |' * len(labels)]
        for profile in ('spec', 'gcc', 'clang'):
            for mode in ('cold', 'resident'):
                result = gate[f'{profile}-{mode}']
                values = [profile, mode, *(str(result[k]) for k in ('passed', 'failed', 'excluded', 'total'))]
                html.append('<tr>' + ''.join(f'<td>{escape(s)}</td>' for s in values) + '</tr>')
                table.append('| ' + ' | '.join(values) + ' |')
        html.append('</tbody></table>')
        md.append('\n'.join(table))
    else:
        paragraph('Complete verified profile results are unavailable for this site revision.')
    heading('C++26 controls', 'controls')
    controls = current.get('controls') if current else None
    if controls:
        paragraph('These C++26 tests in tests/own/c23 are counted separately from C23 cases. '
                  'Peer source files compiled as helpers have no separate verdict.')
        for host, host_name in HOSTS.items():
            totals = Counter(controls[host].values())
            counts = ', '.join(f'{count} {code}' for code, count in sorted(totals.items()))
            paragraph(f'{host_name} · {len(controls[host])} controls · {counts}')
    else:
        paragraph('Complete verified control results are unavailable for this site revision.')
    heading('Native C and C++ interoperability', 'native-abi')
    abi = current.get('native_abi') if current else None
    if abi:
        paragraph('Each host runs GCC and Clang at -O0 and -O2. Records have 48 peer controls and '
                  '576 mixed runs, callbacks 16 and 192, short enums 4 and 48, and stack arguments '
                  '32 and 192. Mixed runs cover both directions, three compatibility profiles and '
                  'cold and resident compilation. Known Darwin stack disagreements (#5033) count as failures.')
        for host, host_name in HOSTS.items():
            paragraph(host_name)
            for suite, label in (('record', 'records'), ('callback', 'callbacks'),
                                 ('short-enum', 'short enums'), ('stack', 'stack arguments')):
                report = abi[suite][host]
                peer, mixed = report['peer'], report['abi']
                paragraph(f"{label} {report['passed']}/{report['total']} · peer {peer['passed']}/{peer['total']} · "
                          f"mixed {mixed['passed']}/{mixed['total']}")
            stack = abi['stack'][host]
            statuses = [f'exit {rc} × {n}' for rc, n in sorted(stack['statuses'].items())]
            fields = [f'{name} × {n}' for name, n in stack['mismatches'].items()]
            paragraph(f"Stack results include {stack['known']} known disagreements and "
                      f"{stack['unexpected']} unexpected failures. " + ' · '.join(statuses + fields))
    else:
        paragraph('Complete native ABI results are unavailable for this site revision.')
    heading('Callbacks and libraries on Linux x86-64', 'libraries')
    paragraph('In C23, int apply(int f(int), int x) takes a pointer to a function. '
              'The mixed library example passes a C++ callback to a C function that folds '
              'a record. A second C function returns a record to the C++ caller.')
    paragraph('At 69b442d9c the Miniz codec built from three unchanged C files with archive and '
              'stdio support disabled. C and C++ consumers passed 768/768 cross-decoding checks. '
              'The separate four-file ZIP build passed 9/12 object checks across three profiles.')
    for label, path in (('Mixed library example', 'tree/69b442d9c/tests/own/c23/structures/mixed'),
                        ('Reproduce the Miniz checks', 'blob/69b442d9c/docs/realworld/miniz.md')):
        url = f'{REPO_URL}/{path}'
        html.append(f'<p><a href="{url}">{label}</a></p>')
        md.append(f'[{label}]({url})')
    heading('First native build on x86-64 Linux', 'native')
    paragraph('Three focused tests passed outside the regular corpus. That first build did not measure '
              'execution on other targets, the full hosted library or freestanding support.')
    html.append('<ul>')
    for name, path, note in NATIVE:
        html.append(f'<li><a href="{source}{path}"><code>{name}</code></a> · {escape(note)}</li>')
        md.append(f'[`{name}`]({source}{path}) · {note}')
    html.append('</ul>')

    heading('Regular corpus at the first native build', 'corpus')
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
    heading('First native build logs', 'evidence')
    paragraph('The x86-64 Linux log includes the native checks. Expand each group above for links to the tested sources.')
    for host, urls in hosts.items():
        for i, url in enumerate(urls, 1):
            label = HOSTS[host] + (f' · shard {i}' if len(urls) > 1 else '')
            html.append(f'<p><a href="{url}">{label}</a></p>')
            md.append(f'[{label}]({url})')
    html.append('</div>')
    data = dict(checkout=checkout, current=current, clause_map=mapping, revision=rev, date=date, hosts=hosts, cases=cases,
                native=[dict(name=n, source=source + path, outcome='PASS', host='linux-x86_64', check=note)
                        for n, path, note in NATIVE])
    return Page('c23/', title, description, 'c23', '\n'.join(html), '\n\n'.join(md)), data
