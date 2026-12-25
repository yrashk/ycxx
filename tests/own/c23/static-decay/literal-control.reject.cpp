// [lex.string]. An ordinary C++ string literal has const elements.
// FLAGS: -pedantic-errors
char *p = "abc"; //! error
