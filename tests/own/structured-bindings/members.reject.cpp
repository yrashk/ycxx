// #285. E's non-static data members must all be direct members of E or of one unambiguous,
// accessible base class of E ([dcl.struct.bind]/6).
struct A { int a; };
struct B { int b; };
struct Both : A, B {};
struct Mixed : A { int c; };
struct Private : private A {};
struct L : A {};
struct R : A {};
struct Diamond : L, R {};

void bind(Both both, Mixed mixed, Private p, Diamond d) {
  auto [x, y] = both; //! error
  auto [m, n] = mixed; //! error
  auto [q] = p; //! error
  auto [z] = d; //! error
}
