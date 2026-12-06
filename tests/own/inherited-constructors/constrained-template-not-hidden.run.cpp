// #308: a derived constructor template hides an inherited one only when the two correspond
// ([namespace.udecl]/11, [basic.scope.scope]): the same template-head, type-constraints and
// requires-clauses included. A differently constrained one hides nothing, so `A(T)` stays a
// candidate.
int which;
template <class T> concept Big = sizeof(T) > 4;

struct A {
  int v;
  template <class T> A(T) : v(0) { which = 1; }
};
// A type-constraint: `D(1)` is A<int>, which D(long) loses to as an exact match.
struct D : A {
  using A::A;
  template <Big T> D(T) : A(0) { which = 2; }
  D(long) : A(0) { which = 3; }
};
// A requires-clause: `E(1)` is A<int>. For `E(1.0)` both are viable, and E's is more
// constrained.
struct E : A {
  using A::A;
  template <class T> requires (sizeof(T) > 4) E(T) : A(0) { which = 2; }
};

int main() {
  D d(1);
  if (which != 1) return 1;
  E e(1);
  if (which != 1) return 2;
  E f(1.0);
  if (which != 2) return 3;
  return 0;
}
