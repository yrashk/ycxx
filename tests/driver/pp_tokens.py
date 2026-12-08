"""Preprocessing token spellings for examples with specified -E output."""
import re
from bisect import bisect_right

from .c23_xid import XID_CONTINUE, XID_START


# Keep literals and pp-numbers whole; punctuation takes the longest matching spelling.
# In particular `+ +` and `++` differ, as do strings with different internal spaces.
UCN_FIXED = r'\\(?:u[0-9a-fA-F]{4}|U[0-9a-fA-F]{8})'
UCN_DELIMITED = r'\\(?:u\{[0-9a-fA-F]+\}|N\{[^}\n]+\})'
FIXED_UCN = re.compile(UCN_FIXED)
QUOTED_LITERAL = r'''"(?:[^"\\\n]|\\.)*" | '(?:[^'\\\n]|\\.)*' '''
RAW_LITERAL = r'R"(?P<delim>[^()\\\s]{0,16})\(.*?\)(?P=delim)"'
MARKER_PATTERN = r'(?P<marker>^[ \t]*\#[ \t]*[0-9]+[ \t]+"(?:[^"\\\n]|\\.)*"(?:[ \t]+[1-4])*[ \t]*$)'


def token_patterns(standard, extra_start=(), extra_continue=()):
    c23 = standard == 'c23'
    if c23:
        identifier_start = '(?:' + '|'.join(('[A-Za-z_]', *extra_start)) + ')'
        identifier_rest = '(?:' + '|'.join(('[0-9A-Za-z_]', *extra_continue)) + ')'
    else:
        ucn = rf'(?:{UCN_FIXED}|{UCN_DELIMITED})'
        identifier_start = rf'(?:[^\W\d]|{ucn})'
        identifier_rest = rf'(?:\w|{ucn})'
    identifier = rf'{identifier_start}{identifier_rest}*'
    literal = QUOTED_LITERAL if c23 else rf'{RAW_LITERAL} | {QUOTED_LITERAL}'
    suffix = '' if c23 else rf'(?:{identifier})?'
    digit_separator = r'[0-9A-Za-z_]' if c23 else identifier_rest
    # N3220 §§6.4.3, 6.4.5–6.4.8. C has digraphs and ::, with no <:: exception.
    cpp_only = '' if c23 else r'<=> | ->\* | \.\* | \^\^ | \[: | :\] |'
    left_bracket = r'<:' if c23 else r'<:(?!:(?![:>]))'
    standalone_ucn = UCN_FIXED + ' | ' if c23 else ''
    other = r'[^ \t\n\v\f\r]' if c23 else r'\S'
    tokens = rf'''
        (?P<comment>//[^\n]*|/\*.*?\*/)
      | (?P<literal>(?:u8|u|U|L)?(?:{literal}){suffix})
      | (?P<number>(?:[0-9]|\.[0-9])(?:[eEpP][+-]|{identifier_rest}|\.|'{digit_separator})*)
      | (?P<identifier>{identifier})
      | {cpp_only} %:%: | >>= | <<= | \.\.\. | :: | -> | \+\+ | -- | << | >>
      | <= | >= | == | != | && | \|\| | [*+/%^&|=-]= | \#\#
      | :> | <% | %> | %: | {left_bracket}
      | {standalone_ucn}{other}
    '''
    flags = re.M | re.S | re.X
    return re.compile(tokens, flags), re.compile(MARKER_PATTERN + '|' + tokens, flags)


PATTERNS = {standard: token_patterns(standard) for standard in ('c++26', 'c23')}


def patterns_for(standard, text):
    if standard != 'c23' or (text.isascii() and '\\' not in text):
        return PATTERNS[standard]
    # N3096 §§6.4.2.1, 6.4.3 and 6.4.8. Add only spellings seen in this text,
    # using the pinned XID ranges irrespective of the host Python's Unicode version.
    characters = {c: c for c in set(text) if not c.isascii()} if not text.isascii() else {}
    for match in FIXED_UCN.finditer(text):
        codepoint = int(match[0][2:], 16)
        if 0xA0 <= codepoint <= 0x10FFFF:
            characters[match[0]] = chr(codepoint)
    start, continuation = [], []
    for spelling, character in sorted(characters.items()):
        codepoint = ord(character)
        if bisect_right(XID_START, codepoint) % 2:
            start.append(re.escape(spelling))
        if bisect_right(XID_CONTINUE, codepoint) % 2:
            continuation.append(re.escape(spelling))
    return token_patterns(standard, start, continuation) if continuation else PATTERNS[standard]


def spellings(text, *, preprocessed=False, standard='c++26'):
    raw, output = patterns_for(standard, text)
    pattern = output if preprocessed else raw
    tokens = []
    for match in pattern.finditer(text):
        if match.lastgroup in ('marker', 'comment'):
            continue
        spelling = match[0]
        # Peers may print a character or its UCN. Compare the designated characters
        # within identifiers and pp-numbers, keeping literal spellings exact.
        if standard == 'c23' and match.lastgroup in ('identifier', 'number'):
            spelling = FIXED_UCN.sub(lambda m: chr(int(m[0][2:], 16)), spelling)
        tokens.append(spelling)
    return tokens


def without_literals(text, *, standard='c++26'):
    """Blank literals for diagnostic marker detection while preserving line numbers."""
    tokens, _ = patterns_for(standard, text)
    return tokens.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]) if m['literal'] else m[0], text)
