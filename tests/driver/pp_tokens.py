"""Preprocessing token spellings for draft examples with specified -E output."""
import re


# Keep literals and pp-numbers whole; punctuation takes the longest matching spelling.
# In particular `+ +` and `++` differ, as do strings with different internal spaces.
UCN = r'\\(?:u[0-9a-fA-F]{4}|U[0-9a-fA-F]{8}|u\{[0-9a-fA-F]+\}|N\{[^}\n]+\})'
IDENTIFIER_START = rf'(?:[^\W\d]|{UCN})'
IDENTIFIER_REST = rf'(?:\w|{UCN})'
IDENTIFIER = rf'{IDENTIFIER_START}{IDENTIFIER_REST}*'
TOKEN_PATTERN = rf'''
    (?P<comment>//[^\n]*|/\*.*?\*/)
  | (?P<literal>(?:u8|u|U|L)?(?:R"(?P<delim>[^()\\\s]{{0,16}})\(.*?\)(?P=delim)"
                         | "(?:[^"\\\n]|\\.)*" | '(?:[^'\\\n]|\\.)*')(?:{IDENTIFIER})?)
  | (?:[0-9]|\.[0-9])(?:[eEpP][+-]|{IDENTIFIER_REST}|\.|'{IDENTIFIER_REST})*
  | {IDENTIFIER}
  | %:%: | <=> | >>= | <<= | ->\* | \.\.\. | :: | \.\* | -> | \+\+ | -- | << | >>
  | <= | >= | == | != | && | \|\| | [*+/%^&|=-]= | \#\# | \^\^
  | :> | <% | %> | %: | <:(?!:(?![:>])) | \[: | :\]
  | \S
'''
MARKER_PATTERN = r'(?P<marker>^[ \t]*\#[ \t]*[0-9]+[ \t]+"(?:[^"\\\n]|\\.)*"(?:[ \t]+[1-4])*[ \t]*$)'
TOKEN = re.compile(TOKEN_PATTERN, re.M | re.S | re.X)
OUTPUT_TOKEN = re.compile(MARKER_PATTERN + '|' + TOKEN_PATTERN, re.M | re.S | re.X)


def spellings(text, *, preprocessed=False):
    pattern = OUTPUT_TOKEN if preprocessed else TOKEN
    return [m[0] for m in pattern.finditer(text) if m.lastgroup not in ('marker', 'comment')]


def without_literals(text):
    """Blank literals for diagnostic marker detection while preserving line numbers."""
    return TOKEN.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]) if m['literal'] else m[0], text)
