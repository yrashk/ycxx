// [lex.ext]: an integer parameter provides no applicable floating literal form.
constexpr int operator""_integer(unsigned long long) { return 1; }
int floating_with_integer_operator() { return 1.0_integer; } //! error
