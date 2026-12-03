// #1747: constant evaluation reads and writes the variant member a mem-initializer made
// active ([class.union.anon], [expr.const]). Changing the active member is #25.
struct U {
  int n;
  union { int i; char c; };
  constexpr U() : n(1), i(7) {}
};
constexpr int read() { U u; return u.i + u.n; }
static_assert(read() == 8);
constexpr int write() { U u; u.i = 9; return u.i; }
static_assert(write() == 9);
template <class C> struct T {
  union { C small; long big; };
  constexpr T(C v) : small(v) {}
};
static_assert(T<char>('x').small == 'x');
