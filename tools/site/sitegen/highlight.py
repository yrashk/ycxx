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
    if (lang or '').lower() in ('cpp', 'c++', 'cxx', 'c', 'hpp'):
        return cpp(code)
    return ''
