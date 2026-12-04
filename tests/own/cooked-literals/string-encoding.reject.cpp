// [lex.ext], [over.literal]: a cooked operator for another encoding is inapplicable (#2202).
using Size = decltype(sizeof 0);
int operator""_length(const char16_t*, Size);
int wrong_encoding() { return "abc"_length; } //! error
