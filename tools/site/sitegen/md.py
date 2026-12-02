"""Markdown from the repository (README.md, docs/*.md, site/pages/*.md) as site HTML.

Links are rewritten so that they work from the site: a document the site renders points to its
page, any other repository path to GitHub, and the Markdown copies for agents get absolute URLs.
"""

import re
from html import escape
from pathlib import Path

from markdown_it import MarkdownIt

from .highlight import fence
from .layout import REPO_URL, SITE_URL

ISSUE = re.compile(r'(?<![\w&/#])#(\d{1,5})\b')
ABSOLUTE = re.compile(r'^(?:[a-z][a-z0-9+.-]*:|//|#)', re.I)


def slug(text, seen):
    """GitHub's heading anchors: lower case, punctuation dropped, spaces to hyphens, deduplicated."""
    s = re.sub(r'[^\w\- ]', '', text.strip().lower()).replace(' ', '-')
    base, n = s, 1
    while s in seen:
        s = f'{base}-{n}'
        n += 1
    seen.add(s)
    return s


class Linker:
    """Where a link written in a repository file goes on the site."""

    def __init__(self, repo, pages):
        self.repo = Path(repo)
        self.pages = pages      # {repository path of a rendered document: site path of its page}

    def target(self, href, source, root):
        """`href` as written in `source` (a repository path), from a page whose root prefix is `root`;
        root=None gives an absolute URL (for the Markdown copies)."""
        if ABSOLUTE.match(href):
            return href
        path, _, frag = href.partition('#')
        frag = '#' + frag if frag else ''
        if not path:
            return href
        rel = (self.repo / Path(source).parent / path).resolve()
        try:
            rel_path = rel.relative_to(self.repo.resolve()).as_posix()
        except ValueError:
            return href
        if rel_path in self.pages:
            site = self.pages[rel_path]
            return (SITE_URL + site if root is None else (root + site or './')) + frag
        if rel_path.startswith('site/') and not rel.exists():
            # A link between the site's own pages (site/pages/*.md links ../features/).
            site = rel_path[len('site/'):] + ('/' if href.endswith('/') and not rel_path.endswith('/') else '')
            return (SITE_URL + site if root is None else root + site) + frag
        kind = 'tree' if rel.is_dir() else 'blob'
        return f'{REPO_URL}/{kind}/main/{rel_path}{frag}'


def _rewrite_html_attrs(html, fix):
    def sub(m):
        attr, quote, value = m.group(1), m.group(2), m.group(3)
        if attr == 'srcset':
            value = ', '.join(' '.join([fix(p.split()[0]), *p.split()[1:]]) for p in value.split(','))
        else:
            value = fix(value)
        return f'{attr}={quote}{value}{quote}'
    return re.sub(r'\b(href|src|srcset)=(["\'])(.*?)\2', sub, html)


class Renderer:
    def __init__(self, linker):
        self.linker = linker
        self.md = MarkdownIt('commonmark', {'html': True, 'highlight': fence}).enable('table').enable('strikethrough')

    def html(self, text, source, root, shift=0, ids=None):
        """`text` (Markdown from repository file `source`) as HTML for a page whose root prefix is
        `root`. `shift` demotes headings (a README `###` under a page `<h2>`)."""
        tokens = self.md.parse(text)
        seen = ids if ids is not None else set()
        fix = lambda h: self.linker.target(h, source, root)
        media = lambda h: h if ABSOLUTE.match(h) else self.media(h, source, root)
        for i, t in enumerate(tokens):
            if t.type in ('heading_open', 'heading_close'):
                level = min(6, int(t.tag[1]) + shift)
                t.tag = f'h{level}'
                if t.type == 'heading_open':
                    text_ = ''.join(c.content for c in tokens[i + 1].children or [] if c.type in ('text', 'code_inline'))
                    t.attrSet('id', slug(text_, seen))
            if t.type == 'html_block':
                t.content = _rewrite_html_attrs(t.content, media)
            depth = 0
            for c in t.children or []:
                if c.type == 'link_open':
                    c.attrSet('href', fix(c.attrGet('href') or ''))
                    depth += 1
                elif c.type == 'link_close':
                    depth -= 1
                elif c.type == 'image':
                    c.attrSet('src', media(c.attrGet('src') or ''))
                elif c.type == 'html_inline':
                    c.content = _rewrite_html_attrs(c.content, media)
                elif c.type == 'text' and depth == 0 and ISSUE.search(c.content):
                    # A bare issue reference ("#123", "(#45, #67)") links to the issue.
                    c.type = 'html_inline'
                    c.content = ISSUE.sub(lambda m: f'<a href="{REPO_URL}/issues/{m.group(1)}">#{m.group(1)}</a>',
                                          escape(c.content))
        return self.md.renderer.render(tokens, self.md.options, {})

    def media(self, href, source, root):
        """Images in the repository are served from GitHub's raw host."""
        path, _, frag = href.partition('#')
        rel = (self.linker.repo / Path(source).parent / path).resolve()
        try:
            rel_path = rel.relative_to(self.linker.repo.resolve()).as_posix()
        except ValueError:
            return href
        if rel_path in self.linker.pages:
            return self.linker.target(href, source, root)
        if rel.suffix.lower() in ('.gif', '.png', '.jpg', '.jpeg', '.svg', '.webp'):
            return f'https://raw.githubusercontent.com/yrashk/ycxx/main/{rel_path}'
        return self.linker.target(href, source, root)

    def markdown(self, text, source):
        """`text` with every relative link made absolute, for the Markdown copies."""
        def link(m):
            return m.group(1) + self.linker.target(m.group(2), source, None) + m.group(3)
        text = re.sub(r'(\]\()([^)\s]+)((?:\s+"[^"]*")?\))', link, text)
        return _rewrite_html_attrs(text, lambda h: self.linker.target(h, source, None))


def section(text, heading):
    """The body of the Markdown section `heading` (its own heading line excluded): up to the next
    heading of the same or a higher level."""
    lines = text.splitlines()
    level = None
    out = []
    for line in lines:
        m = re.match(r'^(#{1,6})\s+(.*?)\s*$', line)
        if level is None:
            if m and m.group(2) == heading:
                level = len(m.group(1))
            continue
        if m and len(m.group(1)) <= level:
            break
        out.append(line)
    if level is None:
        raise KeyError(f'no section "{heading}"')
    return '\n'.join(out).strip() + '\n'


def first_paragraph(text):
    return text.strip().split('\n\n', 1)[0]


def inline(text, issues=True):
    """`code` spans, **bold** and bare issue references (#123) in a short text from TOML or a
    title, escaped. issues=False where the text sits inside a link already."""
    s = escape(text)
    parts = re.split(r'(`[^`]+`)', s)
    for i, part in enumerate(parts):
        if part.startswith('`') and part.endswith('`') and len(part) > 1:
            parts[i] = f'<code>{part[1:-1]}</code>'
        elif issues:
            parts[i] = ISSUE.sub(lambda m: f'<a href="{REPO_URL}/issues/{m.group(1)}">#{m.group(1)}</a>', part)
    return re.sub(r'\*\*([^*]+)\*\*', r'<strong>\1</strong>', ''.join(parts))
