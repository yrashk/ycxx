// #1596: [dcl.init.general], [temp.variadic]:
// Pack expansions in declaration parenthesized initializers across block variables,
// aggregates, scalars, references, auto, CTAD, lambda init-captures, and variable templates.

struct V {
  int a, b;
  constexpr V() : a(10), b(20) {}
  constexpr V(int x) : a(x), b(x * 2) {}
  constexpr V(int x, int y) : a(x), b(y) {}
};

struct Agg {
  int a;
  int b;
};

struct AggDmi {
  int a = 7;
  int b = 11;
};

template <class T = int, class U = int>
struct Box {
  T first{};
  U second{};
  constexpr Box() = default;
  constexpr Box(T x) : first(x), second{} {}
  constexpr Box(T x, U y) : first(x), second(y) {}
};

enum class E { zero = 0, one = 1 };

template <class... A>
constexpr int ctor_test(A... args) {
  V v(args...);
  return v.a + v.b;
}
static_assert(ctor_test() == 30);
static_assert(ctor_test(4) == 12);
static_assert(ctor_test(1, 2) == 3);

template <class... A>
constexpr int partial_pack_test(A... args) {
  V v(5, args...);
  return v.a + v.b;
}
static_assert(partial_pack_test(7) == 12);

template <class... A>
constexpr int agg_test(A... args) {
  Agg a(args...);
  return a.a * 10 + a.b;
}
static_assert(agg_test() == 0);
static_assert(agg_test(3) == 30);
static_assert(agg_test(3, 4) == 34);

template <class... A>
constexpr int agg_dmi_test(A... args) {
  AggDmi a(args...);
  return a.a + a.b;
}
static_assert(agg_dmi_test() == 18);
static_assert(agg_dmi_test(2) == 13);
static_assert(agg_dmi_test(2, 3) == 5);

template <class T, class... A>
constexpr T dep_type_test(A... args) {
  T v(args...);
  return v;
}
static_assert(dep_type_test<int>() == 0);
static_assert(dep_type_test<int>(9) == 9);
static_assert(dep_type_test<V>(2, 5).b == 5);

template <class... A>
constexpr int scalar_empty_or_one(A... args) {
  int x(args...);
  int* p(args...);
  E e(args...);
  return x + (p == nullptr ? 1 : 0) + (e == E::zero ? 2 : 0);
}
static_assert(scalar_empty_or_one() == 3);

template <int... Ns>
constexpr int scalar_one() {
  constexpr int x(Ns...);
  return x;
}
static_assert(scalar_one<>() == 0);
static_assert(scalar_one<42>() == 42);

template <class... A>
constexpr int ref_test(A&... args) {
  int& r(args...);
  return r;
}
constexpr int ref_caller() {
  int n = 19;
  return ref_test(n);
}
static_assert(ref_caller() == 19);

template <int... Ns>
constexpr int nttp_and_stmt_test() {
  constexpr V v((Ns + 1)...);
  V v1(Ns...), v2(Ns...);
  int total = v.a + v.b + v1.a + v2.b;
  if (V u(Ns...); u.a >= 0) total += u.a;
  for (V w(Ns...); w.a > 0;) {
    total += w.b;
    break;
  }
  return total;
}
static_assert(nttp_and_stmt_test<>() == 90);
static_assert(nttp_and_stmt_test<1, 2>() == 11);

template <class... A>
constexpr int auto_and_ctad_test(A... args) {
  auto x(args...);
  auto y = auto(args...);
  Box b(args...);
  auto c = Box(args...);
  return x + y + b.first + c.first;
}
static_assert(auto_and_ctad_test(6) == 24);

template <class... A>
constexpr int ctad_multi_test(A... args) {
  Box b(args...);
  auto c = Box(args...);
  return b.first + b.second + c.first + c.second;
}
static_assert(ctad_multi_test() == 0);
static_assert(ctad_multi_test(3, 5) == 16);

template <class... A>
constexpr int lambda_init_capture_test(A... args) {
  auto f = [x(args...)]() { return x; };
  auto g = [y{args...}]() { return y; };
  return f() + g();
}
static_assert(lambda_init_capture_test(8) == 16);

template <class... A>
int lambda_ref_capture_test(A&... args) {
  auto f = [&r(args...)]() { return r; };
  return f();
}
int lambda_ref_caller() {
  int n = 13;
  return lambda_ref_capture_test(n);
}

constexpr int generic_lambda_test() {
  auto gl = [](auto... xs) {
    V v(xs...);
    return v.a + v.b;
  };
  return gl() + gl(3, 4);
}
static_assert(generic_lambda_test() == 37);

constexpr int sum() { return 0; }
template <class T, class... Rest>
constexpr int sum(T first, Rest... rest) {
  return first + sum(rest...);
}
template <class... A>
constexpr int nested_expansion_test(A... args) {
  V v(sum(args...), sum((args + 1)...));
  return v.a + v.b;
}
static_assert(nested_expansion_test(1, 2) == 8);

// Namespace-scope variable templates with parenthesized pack initializers.
template <int... Ns>
constexpr V gv((Ns + 0)...);
static_assert(gv<>.a == 10 && gv<>.b == 20);
static_assert(gv<1, 2>.a == 1 && gv<1, 2>.b == 2);

template <int... Ns>
constexpr V gv_bare(Ns...);
static_assert(gv_bare<>.a == 10 && gv_bare<3, 4>.b == 4);

template <int... Ns>
constexpr Agg ga((Ns + 0)...);
static_assert(ga<>.a == 0 && ga<>.b == 0);
static_assert(ga<5, 6>.a == 5 && ga<5, 6>.b == 6);

template <int... Ns>
constexpr int gi((Ns + 0)...);
static_assert(gi<> == 0);
static_assert(gi<9> == 9);

// Static local with pack expansion.
template <class... A>
int static_local_test(A... args) {
  static V v(args...);
  return v.a + v.b;
}
int use_static_local() { return static_local_test(1, 2); }
