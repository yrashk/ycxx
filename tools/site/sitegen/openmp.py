"""ycxx.org/openmp/: weighted coverage of the tracked OpenMP feature families."""

from html import escape
from urllib.parse import quote

from .features import issue_link, map_figure
from .layout import Page, REPO_URL

SPEC = 'https://www.openmp.org/spec-html/6.1/openmp.html'
ORACLES = f'{REPO_URL}/issues/2750'


def page(fm):
    inventory = fm['inventory']
    measured = inventory['state'] == 'measured'
    revision = inventory['commit']
    source = f'{REPO_URL}/blob/{revision}'
    manifest = f'{source}/tools/feature-map/openmp.toml'
    verdict = 'outcome' if measured else 'expected'
    evidence = 'Verified Linux x86-64 test results' if measured else 'Checked-in Linux x86-64 test expectations'
    coverage = fm['coverage']
    families = {g['id']: g['name'] for g in fm['groups']}
    rows, markdown_rows, tips = [], [], {}
    for feature in fm['features']:
        key, name, status = feature['id'], feature['name'], feature['status']
        checks = feature['coverage_tests']
        passing = sum(check[verdict] == 'PASS' for check in checks)
        count = f'{passing}/{len(checks)}' if checks else '—'
        tests = sorted({check['id'].partition('#')[0] for check in checks})
        links = [f'<a href="{source}/tests/{quote(test)}">{escape(test.rsplit("/", 1)[-1])}</a>' for test in tests]
        programs = f'<details><summary>{len(tests)} test programs</summary>{" · ".join(links)}</details>' if tests else ''
        issues = ' · '.join(issue_link(number, None) for number in feature['issues'])
        rows.append(f'<tr id="{escape(key)}"><th scope="row">{escape(name)}</th>'
                    f'<td><span class="pill {escape(status)}">{escape(status)}</span></td>'
                    f'<td>{count}{programs}</td><td>{escape(feature["note"])} {issues}</td></tr>')
        markdown_rows.append(f'| {name} | {status} | {count} | ' +
                             ' · '.join(f'[#{n}]({REPO_URL}/issues/{n})' for n in feature['issues']) + ' |')
        tips[key] = {'n': name, 's': status, 'r': feature['rank'], 'g': families[feature['group']],
                     'std': '', 'c': feature['cov'], 'm': feature['measured'], 'programs': feature['programs'],
                     'x': (0, 0), 'cases': (passing, len(checks)), 't': feature['note']}

    score = f'{coverage["weighted"]:.1%}'
    low, high = (f'{coverage[k]:.1%}' for k in ('low', 'high'))
    label = fm['version']
    mark = map_figure(fm, data=tips, label=f'{label} feature map', destination='coverage row')
    how = ('Tile area uses the number of selected test programs on a log scale. Families without selected programs '
           'receive median area. Partial families with at least two checks are scored by their pass rate, capped '
           'between 10% and 90%. Hatched partial tiles use 50% in the score, with the range showing the effect '
           'of assigning them 0% or 100%. The score can change as test outcomes or tile weights change.')
    body = f'''<div class="label">{escape(label)}</div>
<h1>OpenMP support in ycxx</h1>
<p class="lede">Use <code>-fopenmp=experimental</code> for native OpenMP on Linux x86-64.
Follow <a href="{REPO_URL}/issues/2723">the OpenMP implementation</a> for host conformance and target offload.</p>
<p class="note">{evidence} at <code>{escape(revision[:12])}</code> ·
{inventory["distinct_tests"]} named checks in {inventory["distinct_driver_tests"]} programs ·
<a href="../data/openmp-coverage.json">Coverage data</a> · <a href="{SPEC}">OpenMP specification</a></p>
{mark}
<section><h2>Tracked features</h2>
<p>{how} The weighted score covers the tracked inventory.</p>
<div class="lookup" hidden><input type="search" placeholder="Filter OpenMP features and tests" aria-label="Filter OpenMP features and tests"><output aria-live="polite"></output></div>
<div class="table-wrap"><table class="data omp-results"><thead><tr><th>Feature</th><th>Status</th><th>Checks {"passed" if measured else "expected to pass"}</th>
<th>Scope and issues</th></tr></thead><tbody>{''.join(rows)}</tbody></table></div>
<p><a href="{manifest}">Coverage inventory in the repository</a> ·
<a href="{ORACLES}">Published ARB and V&amp;V validation results</a></p></section>'''
    markdown = '\n'.join([f'# {label} support in ycxx', '', 'Use `-fopenmp=experimental` on Linux x86-64.', '',
                          f'{evidence} at `{revision[:12]}`. The tracked weighted score is {score} '
                          f'with a range of {low} to {high}.', '', how, '',
                          '| Feature | Status | Checks | Issues |', '| --- | --- | --- | --- |', *markdown_rows, '',
                          '[Coverage data](https://ycxx.org/data/openmp-coverage.json) · '
                          f'[Coverage inventory]({manifest}) · [Published ARB and V&V validation results]({ORACLES}) · '
                          f'[OpenMP implementation]({REPO_URL}/issues/2723)'])
    return Page('openmp/', 'OpenMP', 'Experimental host OpenMP support, weighted coverage, and target offload progress.',
                'openmp', body, markdown, js=['map.js', 'openmp.js'], wide=True)
