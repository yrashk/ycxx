// #1747, #25: assigning an inactive variant member of an anonymous union makes it the active
// member in constant evaluation ([class.union.general]/6), as basic_string's constexpr paths do.
// XFAIL: ycxx constant evaluation does not change a union's active member yet (#25)
struct U {
  int n;
  union { int i; char c; };
  constexpr U() : n(1), i(7) {}
};
constexpr int change() { U u; u.c = 3; return u.c; }
static_assert(change() == 3);
