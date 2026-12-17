// N3096 6.4.8p1, preprocessing-number digit and nondigit continuations.
// PP-EXPECT: 1 'a' 1 '7' 1 '_' 1 'ab' 1 '\n' 1 '\x41' 1 '+' 1 'z' 1 L'x' 1 "q" .5 'b' 1'000
// XFAIL: clang Clang 23 -E emits 1'a' without a separator, changing the tokens on re-lexing (#4059).
#define P 1
#define F .5

P'a'
P'7'
P'_'
P'ab'
P'\n'
P'\x41'
P'+'
P 'z'
P L'x'
P"q"
F'b'
1'000
