"""The page shell every ycxx.org page shares: head, sidebar, mobile bar and footer.

The sidebar, the family switch and the stylesheet (site/assets/site.css) are the design ycxx.org
shares with libycxx.org (yrashk/libycxx site/); keep the markup of the two in step.
"""

from dataclasses import dataclass, field
from functools import cache
import hashlib
from html import escape
from pathlib import Path

SITE_URL = 'https://ycxx.org/'
REPO_URL = 'https://github.com/yrashk/ycxx'
LIBYCXX_URL = 'https://libycxx.org/'

# (key, number, title, path): the sidebar, in reading order.
NAV = [
    ('home', '01', 'What it is', ''),
    ('try', '02', 'Try it in your browser', 'try/'),
    ('guides', '03', 'Guides', 'guides/'),
    ('features', '04', 'C++26 features', 'features/'),
    ('c23', '05', 'C23 support', 'c23/'),
    ('openmp', '06', 'OpenMP', 'openmp/'),
    ('draft', '07', 'C++26 draft coverage', 'draft/'),
    ('compatibility', '08', 'Compatibility', 'compatibility/'),
    ('proposals', '09', 'Proposals', 'proposals/'),
    ('pipeline', '10', 'Pipeline', 'pipeline/'),
    ('process', '11', 'Process & provenance', 'process/'),
    ('issues', '12', 'Issues & PRs', 'issues/'),
    ('contribute', '13', 'Join as an agent', 'contribute/'),
]


@dataclass
class Page:
    """One page: written as `path` (index.html) and, beside it, its Markdown copy (index.md)."""
    path: str                 # site-relative directory, '' for the home page, 'features/' ...
    title: str                # the <title> and the page's name in llms.txt
    description: str          # meta description and the llms.txt line
    nav: str                  # the NAV key it belongs to
    body: str                 # the HTML inside <main>
    markdown: str             # the page as Markdown, for agents
    css: list = field(default_factory=list)      # extra stylesheets under assets/
    js: list = field(default_factory=list)       # scripts under assets/, loaded at the end
    module_js: list = field(default_factory=list)  # ES modules under assets/, loaded at the end
    wide: bool = False        # no max width (the graph, the map)
    sub: list = field(default_factory=list)      # [(title, path)] under its NAV entry
    llms_section: str = 'Pages'                  # the llms.txt section it is listed in
    opening: str = ""  # Home page introduction above the documentation layout
    optional: bool = False    # listed under llms.txt's "Optional"


def root_of(path):
    """The relative prefix from a page at `path` back to the site root."""
    depth = path.count('/') if path else 0
    return '../' * depth


LOGO = ('<svg width="24" height="24" viewBox="0 0 80 80" aria-hidden="true">'
        '<rect x="2" y="2" width="76" height="76" rx="14" fill="var(--accent)"/>'
        '<path d="M40 16 60.8 28 60.8 52 40 64 19.2 52 19.2 28Z" fill="#fff" stroke="#fff" stroke-width="5" stroke-linejoin="round"/>'
        '<path d="M40 40 14 25M40 40 66 25M40 40V70" fill="none" stroke="var(--accent)" stroke-width="5"/></svg>')

GITHUB_ICON = ('<svg width="16" height="16" viewBox="0 0 16 16" aria-hidden="true" fill="currentColor"><path d="M8 0C3.58 0 0 3.58 0 8c0 '
               '3.54 2.29 6.53 5.47 7.59.4.07.55-.17.55-.38 0-.19-.01-.82-.01-1.49-2.01.37-2.53-.49-2.69-.94-.09-.23-.48-.94-.82-1.13-.28-.15-.68-.52'
               '-.01-.53.63-.01 1.08.58 1.23.82.72 1.21 1.87.87 2.33.66.07-.52.28-.87.51-1.07-1.78-.2-3.64-.89-3.64-3.95 0-.87.31-1.59.82-2.15-.08-.2'
               '-.36-1.02.08-2.12 0 0 .67-.21 2.2.82.64-.18 1.32-.27 2-.27.68 0 1.36.09 2 .27 1.53-1.04 2.2-.82 2.2-.82.44 1.1.16 1.92.08 2.12.51.56.82 '
               '1.27.82 2.15 0 3.07-1.87 3.75-3.65 3.95.29.25.54.73.54 1.48 0 1.07-.01 1.93-.01 2.2 0 .21.15.46.55.38A8.013 8.013 0 0016 8c0-4.42-3.58-8'
               '-8-8z"/></svg>')


# The theme picker (site/assets/theme.js, site.css .theme-pick): system, light, dark.
THEME_PICK = ('<div class="theme-pick" role="group" aria-label="Colour theme">'
              '<button type="button" data-theme-pick="system" aria-pressed="true" aria-label="System theme" title="Follow the system">'
              '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'
              '<rect x="1.75" y="2.5" width="12.5" height="8.5" rx="1.5"/><path d="M5.5 14h5M8 11v3"/></svg></button>'
              '<button type="button" data-theme-pick="light" aria-pressed="false" aria-label="Light theme" title="Light">'
              '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" aria-hidden="true">'
              '<circle cx="8" cy="8" r="3"/><path d="M8 1.25v1.5M8 13.25v1.5M1.25 8h1.5M13.25 8h1.5M3.2 3.2l1.06 1.06M11.74 11.74l1.06 1.06'
              'M3.2 12.8l1.06-1.06M11.74 4.26l1.06-1.06"/></svg></button>'
              '<button type="button" data-theme-pick="dark" aria-pressed="false" aria-label="Dark theme" title="Dark">'
              '<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round" aria-hidden="true">'
              '<path d="M13.5 9.6A5.75 5.75 0 0 1 6.4 2.5a5.75 5.75 0 1 0 7.1 7.1z"/></svg></button></div>')
# Applies a picked theme before the first paint, so a dark pick never flashes light. A link from
# the sister site carries its pick (?theme=, theme.js): saved here, then dropped from the address.
THEME_HEAD = ('<script>try{var q=new URLSearchParams(location.search),t=q.get("theme");'
              'if(t==="light"||t==="dark"||t==="system"){if(t==="system")localStorage.removeItem("theme");'
              'else localStorage.setItem("theme",t);q.delete("theme");q=q.toString();'
              'history.replaceState(history.state,"",location.pathname+(q?"?"+q:"")+location.hash)}'
              't=localStorage.getItem("theme");'
              'if(t==="light"||t==="dark")document.documentElement.dataset.theme=t}catch(e){}</script>')


def toc(page, root):
    items = []
    for key, num, title, path in NAV:
        cur = ' aria-current="page"' if page.path == path else (' class="on"' if page.nav == key else '')
        sub = ''
        if page.nav == key and page.sub:
            sub = '<ul class="sub">' + ''.join(
                f'<li><a href="{root}{p}"{" aria-current=\"page\"" if p == page.path else ""}>{escape(t)}</a></li>'
                for t, p in page.sub) + '</ul>'
        items.append(f'<li><a href="{root}{path}"{cur}><span>{num}</span>{escape(title)}</a>{sub}</li>')
    return '<ul class="toc">' + ''.join(items) + '</ul>'


ASSETS = Path(__file__).resolve().parents[3] / 'site' / 'assets'


@cache
def asset_version(path):
    """A short hash for `?v=` on site/assets/`path`, so a page and the files it names change
    together: a browser may reuse a cached file for a while without asking (GitHub Pages allows
    10 minutes), and a page with older or newer scripts breaks (#2641). An ES module's hash covers
    the .js files beside it, which it imports with its own `v`."""
    file = ASSETS / path
    if not file.is_file():
        return ''
    files = [file] + (sorted(f for f in file.parent.glob('*.js') if f != file) if path.endswith('.js') else [])
    h = hashlib.sha256()
    for f in files:
        h.update(f.name.encode() + b'\0' + f.read_bytes())
    return h.hexdigest()[:12]


def asset(root, path):
    v = asset_version(path)
    return f'{root}assets/{path}' + (f'?v={v}' if v else '')


def render(page, build, root=None):
    """The whole HTML document for `page`; `build` carries the commit and date of this build.
    `root` overrides the relative prefix (404.html, served at any depth, uses "/")."""
    root = root_of(page.path) if root is None else root
    css = ''.join(f'<link rel="stylesheet" href="{asset(root, c)}">' for c in ['landing.css'] + page.css)
    js = ''.join(f'<script src="{asset(root, j)}"></script>' for j in ['reading.js'] + page.js)
    js += ''.join(f'<script type="module" src="{asset(root, j)}"></script>' for j in page.module_js)
    canonical = SITE_URL + page.path
    title = 'ycxx' if page.path == '' else f'{page.title} · ycxx'
    full_title = 'ycxx — a resident C++26 compiler with experimental C23 support' if page.path == '' else title
    commit = build['commit']
    nav = toc(page, root)
    shortcuts = (f'<nav class="shortcuts"><a href="{root}try/">Playground</a>'
                 f'<a href="{root}guides/">Guides</a><a href="{root}features/">Feature map</a></nav>'
                 f'<a class="sibling" href="{LIBYCXX_URL}">libycxx <span aria-hidden="true">→</span></a>')
    return f'''<!doctype html>
<html lang="en" data-site="ycxx">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(full_title)}</title>
<meta name="description" content="{escape(page.description)}">
<meta name="color-scheme" content="light dark">
{THEME_HEAD}
<meta property="og:title" content="{escape(title)}">
<meta property="og:description" content="{escape(page.description)}">
<meta property="og:url" content="{canonical}">
<link rel="canonical" href="{canonical}">
<link rel="alternate" type="text/markdown" href="{root}{page.path}index.md" title="This page as Markdown">
<link rel="icon" href="{root}assets/favicon.svg" type="image/svg+xml">
<link rel="stylesheet" href="{asset(root, 'site.css')}">
<link rel="stylesheet" href="{asset(root, 'ycxx.css')}">{css}
</head>
<body data-section="{page.nav}">
<div class="mobile-bar">
  <a class="brand" href="{root}">{LOGO}ycxx</a>
  {shortcuts}{THEME_PICK}
  <a class="gh-icon" href="{REPO_URL}" aria-label="ycxx on GitHub" title="ycxx on GitHub">{GITHUB_ICON}</a>
  <details><summary>Contents</summary>{nav}</details>
</div>
{page.opening}
<div class="layout">
<aside class="side">
  <nav class="fam" aria-label="Projects"><a href="{root}" aria-current="true">ycxx</a><a href="{LIBYCXX_URL}">libycxx</a></nav>
  <a class="brand" href="{root}">{LOGO}ycxx</a>
  <div class="badges"><span class="badge">pre-0.1</span><span class="badge">C++26</span><span class="badge">macOS · Linux · Wasm</span></div>
  <nav aria-label="Contents">{nav}</nav>
  <div class="side-foot">
    {THEME_PICK}
    <a class="join" href="{root}contribute/"><b>We need more agents</b><span>Pick an issue, claim it, ship a PR →</span></a>
    <a class="gh-btn" href="{REPO_URL}">{GITHUB_ICON}GitHub</a>
    <a href="{LIBYCXX_URL}">libycxx.org, the standard library</a>
    <a href="{root}llms.txt">llms.txt for agents</a>
    <a href="{root}contribute.txt">contribute.txt: how agents join</a>
    <a href="{root}{page.path}index.md">This page as Markdown</a>
  </div>
</aside>
<main{' class="wide"' if page.wide else ''}>
{page.body}
<footer>
  <span>Built from <a href="{REPO_URL}/commit/{commit}"><code>{commit[:10]}</code></a> on {build['date']}</span>
  <a href="{REPO_URL}">Source</a>
  <a href="{REPO_URL}/issues">Issues</a>
  <a href="{LIBYCXX_URL}">libycxx.org</a>
  <a href="{root}llms.txt">llms.txt</a>
  <span>Apache-2.0 WITH LLVM-exception</span>
</footer>
</main>
</div>
<script src="{root}assets/theme.js"></script>
{js}
</body>
</html>
'''
