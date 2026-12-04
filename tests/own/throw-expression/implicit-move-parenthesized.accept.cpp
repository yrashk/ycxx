// [expr.prim.id.unqual]/4: a parenthesized name is moved by `throw` as by `return`.
// XFAIL: gcc GCC 16 does not move a parenthesized throw operand; -fcompat=gcc follows it (docs/compatibility.toml, throw-parenthesized-move)
struct Picky {
  Picky(int);
  Picky(const Picky&);
  Picky(Picky&) = delete;
  Picky(Picky&&);
};

void local() {
  Picky picky(1);
  throw (picky);
}

void parameter(Picky picky) { throw ((picky)); }

Picky returned() {
  Picky picky(1);
  return (picky);
}
