// #2098: a defaulted copy or move assignment operator or constructor of a class template, or of a
// member class of one, with a value-dependent noexcept-specifier ([dcl.fct.def.default]/2,
// [except.spec]/13): each specialization evaluates its own condition. `<stacktrace>`'s
// `basic_stacktrace& operator=(basic_stacktrace&&) noexcept(...) = default;`.
// EXIT: 0
struct Throwing {
  Throwing() = default;
  Throwing(Throwing&&) noexcept(false) {}
  Throwing& operator=(Throwing&&) noexcept(false) { return *this; }
  Throwing& operator=(const Throwing&) noexcept(false) { return *this; }
};
template <class A> struct S {
  A a;
  S() = default;
  S(const S&) = default;
  S(S&&) noexcept(__is_nothrow_constructible(A, A&&)) = default;
  S& operator=(const S&) noexcept(__is_nothrow_assignable(A&, const A&)) = default;
  S& operator=(S&&) noexcept(__is_nothrow_assignable(A&, A&&)) = default;
};
template <class A> struct O {
  struct N {
    A a;
    N() = default;
    N& operator=(N&&) noexcept(sizeof(A) > 1) = default;
  };
};
S<int> s, t;
S<Throwing> u, v;
static_assert(noexcept(s = static_cast<S<int>&&>(t)));
static_assert(noexcept(s = t));
static_assert(!noexcept(u = static_cast<S<Throwing>&&>(v)));
static_assert(!noexcept(u = v));
static_assert(__is_nothrow_constructible(S<int>, S<int>&&));
static_assert(!__is_nothrow_constructible(S<Throwing>, S<Throwing>&&));
O<int>::N n1, n2;
O<char>::N c1, c2;
static_assert(noexcept(n1 = static_cast<O<int>::N&&>(n2)));
static_assert(!noexcept(c1 = static_cast<O<char>::N&&>(c2)));
int main() {
  t.a = 3;
  s = static_cast<S<int>&&>(t);
  u = static_cast<S<Throwing>&&>(v);
  u = v;
  n2.a = 4;
  n1 = static_cast<O<int>::N&&>(n2);
  S<int> w(static_cast<S<int>&&>(s));
  return w.a + n1.a - 7;
}
