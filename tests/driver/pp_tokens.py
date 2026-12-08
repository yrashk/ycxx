"""Preprocessing token spellings for examples with specified -E output."""
import re


# Keep literals and pp-numbers whole; punctuation takes the longest matching spelling.
# In particular `+ +` and `++` differ, as do strings with different internal spaces.
UCN_FIXED = r'\\(?:u[0-9a-fA-F]{4}|U[0-9a-fA-F]{8})'
UCN_DELIMITED = r'\\(?:u\{[0-9a-fA-F]+\}|N\{[^}\n]+\})'
QUOTED_LITERAL = r'''"(?:[^"\\\n]|\\.)*" | '(?:[^'\\\n]|\\.)*' '''
RAW_LITERAL = r'R"(?P<delim>[^()\\\s]{0,16})\(.*?\)(?P=delim)"'
MARKER_PATTERN = r'(?P<marker>^[ \t]*\#[ \t]*[0-9]+[ \t]+"(?:[^"\\\n]|\\.)*"(?:[ \t]+[1-4])*[ \t]*$)'


def token_patterns(standard):
    c23 = standard == 'c23'
    ucn = UCN_FIXED if c23 else rf'(?:{UCN_FIXED}|{UCN_DELIMITED})'
    identifier_start = rf'(?:[^\W\d]|{ucn})'
    identifier_rest = rf'(?:\w|{ucn})'
    identifier = rf'{identifier_start}{identifier_rest}*'
    literal = QUOTED_LITERAL if c23 else rf'{RAW_LITERAL} | {QUOTED_LITERAL}'
    suffix = '' if c23 else rf'(?:{identifier})?'
    digit_separator = r'[0-9A-Za-z_]' if c23 else identifier_rest
    # N3220 §§6.4.3, 6.4.5–6.4.8. C has digraphs and ::, with no <:: exception.
    cpp_only = '' if c23 else r'<=> | ->\* | \.\* | \^\^ | \[: | :\] |'
    left_bracket = r'<:' if c23 else r'<:(?!:(?![:>]))'
    tokens = rf'''
        (?P<comment>//[^\n]*|/\*.*?\*/)
      | (?P<literal>(?:u8|u|U|L)?(?:{literal}){suffix})
      | (?:[0-9]|\.[0-9])(?:[eEpP][+-]|{identifier_rest}|\.|'{digit_separator})*
      | {identifier}
      | {cpp_only} %:%: | >>= | <<= | \.\.\. | :: | -> | \+\+ | -- | << | >>
      | <= | >= | == | != | && | \|\| | [*+/%^&|=-]= | \#\#
      | :> | <% | %> | %: | {left_bracket}
      | \S
    '''
    flags = re.M | re.S | re.X
    return re.compile(tokens, flags), re.compile(MARKER_PATTERN + '|' + tokens, flags)


PATTERNS = {standard: token_patterns(standard) for standard in ('c++26', 'c23')}


def spellings(text, *, preprocessed=False, standard='c++26'):
    raw, output = PATTERNS[standard]
    pattern = output if preprocessed else raw
    return [m[0] for m in pattern.finditer(text) if m.lastgroup not in ('marker', 'comment')]


def without_literals(text, *, standard='c++26'):
    """Blank literals for diagnostic marker detection while preserving line numbers."""
    tokens, _ = PATTERNS[standard]
    return tokens.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]) if m['literal'] else m[0], text)
