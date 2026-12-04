// [class.copy.ctor]/7 (#244): an implicit copy constructor that takes `X&` cannot copy a const X.
struct M {
  M();
  M(M&);
};
struct X { M m; X(); };
void copy(const X& x) {
  X y(x);  //! error
}
