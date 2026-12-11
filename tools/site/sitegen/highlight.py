"""C++ syntax highlighting for the site's code blocks: the pipeline example, the feature probes
and the guides' ```cpp fences. A lexer of the kinds a reader tells apart (keywords, types,
literals, comments, preprocessor lines, names before a call), emitting the shared design's
token classes (site.css: .t-k, .t-s, .t-n, .t-c, .t-p, .t-f). It colors; it does not parse."""

import re
from html import escape

KEYWORDS = set('''alignas alignof asm auto break case catch class concept const consteval constexpr constinit
const_cast continue co_await co_return co_yield decltype default delete do dynamic_cast else enum explicit
export extern false final for friend goto if import inline module mutable namespace new noexcept nullptr
operator override private protected public reinterpret_cast requires return sizeof static static_assert
static_cast struct switch template this thread_local throw true try typedef typeid typename union using
virtual volatile while contract_assert pre post match'''.split())
TYPES = set('''bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t
size_t ptrdiff_t nullptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t'''.split())

TOKEN = re.compile(r'''
  (?P<c>//[^\n]*|/\*.*?\*/)
 |(?P<p>^[ \t]*\#[^\n]*)
 |(?P<s>(?:u8|u|U|L)?R"(?P<d>[^(\s]{0,16})\(.*?\)(?P=d)"|(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*"|(?:u8|u|U|L)?'(?:\\.|[^'\\\n])+')
 |(?P<n>\b(?:0[xX][0-9a-fA-F']+|0[bB][01']+|\d[\d']*(?:\.\d*)?(?:[eE][+-]?\d+)?)[uUlLfFzZ]*\b)
 |(?P<w>[A-Za-z_]\w*)
''', re.S | re.M | re.X)


def cpp(code):
    """`code` as HTML with token spans."""
    out, pos = [], 0
    for m in TOKEN.finditer(code):
        out.append(escape(code[pos:m.start()]))
        text = m.group(0)
        kind = m.lastgroup if m.lastgroup != 'd' else 's'
        if m.group('s') is not None:
            kind = 's'
        if kind == 'w':
            if text in KEYWORDS:
                cls = 't-k'
            elif text in TYPES:
                cls = 't-k'
            elif re.match(r'\s*[(<]', code[m.end():m.end() + 2]) and not text[0].isupper():
                cls = 't-f'
            else:
                cls = None
        else:
            cls = {'c': 't-c', 'p': 't-p', 's': 't-s', 'n': 't-n'}[kind]
        out.append(f'<span class="{cls}">{escape(text)}</span>' if cls else escape(text))
        pos = m.end()
    out.append(escape(code[pos:]))
    return ''.join(out)


def fence(code, lang, _attrs=''):
    """markdown-it-py's `highlight` hook: C++ fences are colored, the rest left as they are."""
    if (lang or '').lower() in ('cpp', 'c++', 'cxx', 'c', 'hpp', 'h'):
        return cpp(code)
    return ''


YCXX_BUILD_KEYS = set('''cpp library executable test package target module sources headers
public_include_dirs include_dirs deps defines flags cflags cxxflags ldflags std output name
true false'''.split())

YCXX_BUILD_TOKEN = re.compile(r'''
  (?P<c>\#[^\n]*)
 |(?P<s>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
 |(?P<n>\b\d+(?:\.\d+)?\b)
 |(?P<w>[A-Za-z_][\w-]*)
''', re.M | re.X)


def ycxx_build(code):
    """Highlight `build.ycxx` project files using the site's token classes."""
    out, pos = [], 0
    for m in YCXX_BUILD_TOKEN.finditer(code):
        out.append(escape(code[pos:m.start()]))
        text = m.group(0)
        kind = m.lastgroup
        if kind == 'w':
            cls = 't-k' if text in YCXX_BUILD_KEYS else ('t-f' if code[m.end():m.end() + 1] == '.' else None)
        else:
            cls = {'c': 't-c', 's': 't-s', 'n': 't-n'}[kind]
        out.append(f'<span class="{cls}">{escape(text)}</span>' if cls else escape(text))
        pos = m.end()
    out.append(escape(code[pos:]))
    return ''.join(out)


MD_INLINE_TOKEN = re.compile(r'''
  (?P<s>`[^`\n]+`)
 |(?P<k>\*\*[^*\n]+\*\*)
 |(?P<v>\[[^\]\n]+\]\([^)\n]+\))
''', re.X)


def markdown(code):
    """Lightweight syntax highlighting for sample README.md source views."""
    out_lines = []
    in_fence = False
    fence_lang = ''
    for line in code.split('\n'):
        stripped = line.lstrip()
        if stripped.startswith('```'):
            in_fence = not in_fence
            fence_lang = stripped[3:].strip().lower() if in_fence else ''
            out_lines.append(f'<span class="t-c">{escape(line)}</span>')
            continue
        if in_fence:
            out_lines.append(cpp(line) if fence_lang in ('cpp', 'c++', 'cxx', 'c', 'hpp', 'h')
                             else f'<span class="t-s">{escape(line)}</span>')
            continue
        if stripped.startswith('#'):
            out_lines.append(f'<span class="t-k">{escape(line)}</span>')
            continue
        buf, pos = [], 0
        for m in MD_INLINE_TOKEN.finditer(line):
            buf.append(escape(line[pos:m.start()]))
            cls = {'s': 't-s', 'k': 't-f', 'v': 't-v'}[m.lastgroup]
            buf.append(f'<span class="{cls}">{escape(m.group(0))}</span>')
            pos = m.end()
        buf.append(escape(line[pos:]))
        out_lines.append(''.join(buf))
    return '\n'.join(out_lines)


SPAN_TAG = re.compile(r'(<span class="[^"]+">|</span>)')


def highlight_lines(html_str):
    """Split highlighted HTML into per-line fragments, balancing any <span> across newlines."""
    lines = []
    open_spans = []
    for raw_line in html_str.split('\n'):
        prefix = ''.join(open_spans)
        for m in SPAN_TAG.finditer(raw_line):
            tag = m.group(1)
            if tag == '</span>':
                if open_spans:
                    open_spans.pop()
            else:
                open_spans.append(tag)
        suffix = '</span>' * len(open_spans)
        lines.append(f'{prefix}{raw_line}{suffix}')
    return lines


def source_lines(path, code):
    """Return `(language_label, highlighted_lines)` for a sample source file."""
    code = code.rstrip('\n')
    suffix = path.rsplit('.', 1)[-1].lower() if '.' in path else ''
    if suffix in ('cpp', 'cc', 'cxx', 'cppm', 'ixx'):
        return 'C++26', highlight_lines(cpp(code))
    if suffix in ('h', 'hpp', 'hh'):
        return 'C++ header', highlight_lines(cpp(code))
    if suffix == 'ycxx':
        return 'build.ycxx', highlight_lines(ycxx_build(code))
    if suffix == 'md':
        return 'Markdown', highlight_lines(markdown(code))
    return suffix.upper() or 'Text', [escape(line) for line in code.split('\n')]

