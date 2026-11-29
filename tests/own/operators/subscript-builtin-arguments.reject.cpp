// #296: the built-in subscript operator takes exactly one initializer-clause, not a
// braced-init-list ([expr.sub]/2). GCC reads `a[1, 2]` as a comma expression with a warning;
// `-fcompat=gcc` follows it (docs/compatibility.toml, `subscript-expression-list`).
int a[4];
int* p = a;
int two() { return a[1, 2]; } //! error
int none() { return p[]; } //! error
int braced() { return a[{1}]; } //! error
template <class... I> int pack(I... i) { return a[i...]; }
int expanded() { return pack(1, 2); } //! error@-1
