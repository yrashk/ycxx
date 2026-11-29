// #296: `operator[]` is chosen by overload resolution over the class's members ([over.sub]/1,
// [over.match.oper]/3), not the built-in operator.
struct M {
  int operator[](int, int) const;
  int operator[](long, long) const;
};
struct None {};
int arity(M m) { return m[1]; } //! error
int ambiguous(M m) { return m[1, 2L]; } //! error
int missing(None n) { return n[1, 2]; } //! error
int single(None n) { return n[1]; } //! error
