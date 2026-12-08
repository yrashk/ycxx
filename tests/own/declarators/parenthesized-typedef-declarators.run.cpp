// Parenthesized declarators after unqualified and qualified typedef-names at namespace, class,
// and statement scope ([dcl.meaning], [stmt.ambig]), plus trailing-attribute special members
// and functional-cast expression preservation.
// EXIT: 0

typedef int T;
T (fn)(int);
T (fn)(int x) { return x + 1; }
T (arr)[4] = {1, 2, 3, 4};

namespace N {
using T = int;
}
N::T (qfn)(int);
N::T (qfn)(int x) { return x + 1; }
N::T (qarr)[3] = {1, 2, 3};

struct S {
  using MyT = int;
  int v = 0;
  S() = default;
  S(int x) [[gnu::cold]] : v(x) {}
  ~S() [[gnu::cold]] {}
  operator int() { return v; }
  MyT (m)(int x) { return x + 2; }
  MyT (marr)[2] = {5, 6};
  N::T (mfn)(int x) { return x + 2; }
  N::T (qmarr)[2] = {4, 5};
};

struct Callable {
  int base;
  Callable(int b) : base(b) {}
  int operator()(int y) const { return base + y; }
  int operator[](int i) const { return base + i; }
};

int main() {
  S s(3);
  int iv = s;
  if (iv != 3) return 1;
  if (fn(1) + arr[3] + s.m(1) + s.marr[1] != 15) return 2;
  if (qfn(1) + qarr[2] + s.mfn(1) + s.qmarr[1] != 13) return 3;

  // Statement-scope parenthesized declarators after typedef-names.
  T (larr)[4] = {1, 2, 3, 4};
  typedef T (local_fn_t)(int);
  static_assert(__is_same(local_fn_t, int(int)));
  T (*lfp)(int) = fn;
  N::T (lqarr)[2] = {7, 8};
  if (larr[3] + lfp(2) + lqarr[1] != 15) return 4;

  // Functional-cast expressions followed by call/subscript remain expressions.
  int x = 10;
  int r1 = Callable(x)(5);
  int r2 = Callable(x)[2];
  Callable(1)(2);
  Callable(x + 1)[0];
  int r3 = Callable(x)(3) + Callable(x)[4];
  if (r1 != 15 || r2 != 12 || r3 != 27) return 5;
  return 0;
}
