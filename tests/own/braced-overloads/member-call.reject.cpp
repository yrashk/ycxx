// A braced list argument of a member call that no candidate accepts, or that two accept equally
// ([over.ics.list], [over.match.best]) (#1786).
struct P { int a, b; };
struct R { int a, b; };
struct S {
  int f(P p) { return p.a; }
  int g(P) { return 1; }
  int g(R) { return 2; }
  int h(P&) { return 3; }
  template <class T> int t(T) { return 4; }
};

int main() {
  S s;
  int sum = 0;
  sum += s.f({1, 2, 3}); //! error
  sum += s.g({1, 2}); //! error
  sum += s.h({1, 2}); //! error
  sum += s.t({1, 2}); //! error
  return sum;
}
