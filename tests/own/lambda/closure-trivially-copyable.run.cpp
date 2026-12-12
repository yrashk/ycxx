// #218, [expr.prim.lambda.closure]/14, [class.prop]/1, [meta.unary.prop]: a closure type has
// defaulted copy and move constructors, an implicit destructor, and with a lambda-capture a deleted
// copy assignment and no move assignment. It is trivially copyable when the constructors and
// destructor its captures give it are trivial: by-reference and scalar, array and trivially
// copyable class captures, a capture-default, init-captures, mutable and generic lambdas, and in
// function templates. A captured class with a user-provided copy constructor or destructor, or a
// move-only one, makes it not trivially copyable.
struct S {
  S() {}
  S(const S&) {}
};
struct D {
  ~D() {}
};
struct M {
  M() {}
  M(M&&) {}
};
struct T {
  int a;
};
int g;

template <class F> constexpr bool copyable = __is_trivially_copyable(F);

template <class U> int in_template(U u) {
  auto by_copy = [u] { return u.a; };
  auto owner = [u, s = S{}] { return u.a; };
  static_assert(__is_trivially_copyable(decltype(by_copy)));
  static_assert(!__is_trivially_copyable(decltype(owner)));
  static_assert(copyable<decltype(by_copy)>);
  return by_copy() + owner();
}

// A trivially copyable closure passed by value.
template <class F> static int call(F f) { return f(); }

int main() {
  int i = 0;
  T t{};
  S s;
  D d;
  int arr[3]{};
  auto none = [] { return 1; };
  auto by_copy = [i, t] { return i + t.a; };
  auto by_ref = [&i] { return i; };
  auto defaulted = [=] { return 0; };
  auto array = [arr] { return arr[0]; };
  auto init = [p = &g, k = 2] { return *p + k; };
  auto mut = [i]() mutable { return ++i; };
  auto generic = [i](auto x) { return x + i; };
  auto user_copy = [s] {};
  auto user_dtor = [&d, dd = D{}] {};
  auto move_only = [m = M{}] {};
  auto nested = [by_copy] { return by_copy(); };
  auto nested_owner = [user_copy] {};
  static_assert(__is_trivially_copyable(decltype(none)));
  static_assert(__is_trivially_copyable(decltype(by_copy)));
  static_assert(__is_trivially_copyable(decltype(by_ref)));
  static_assert(__is_trivially_copyable(decltype(defaulted)));
  static_assert(__is_trivially_copyable(decltype(array)));
  static_assert(__is_trivially_copyable(decltype(init)));
  static_assert(__is_trivially_copyable(decltype(mut)));
  static_assert(__is_trivially_copyable(decltype(generic)));
  static_assert(!__is_trivially_copyable(decltype(user_copy)));
  static_assert(!__is_trivially_copyable(decltype(user_dtor)));
  static_assert(!__is_trivially_copyable(decltype(move_only)));
  static_assert(__is_trivially_copyable(decltype(nested)));
  static_assert(!__is_trivially_copyable(decltype(nested_owner)));
  static_assert(__is_trivially_copyable(const decltype(by_copy)[2]));
  static_assert(copyable<decltype(init)> && !copyable<decltype(user_copy)>);
  static_assert(__is_empty(decltype(none)));
  static_assert(__is_empty(decltype(defaulted)));
  static_assert(!__is_empty(decltype(by_copy)));
  int r = none() + by_copy() + by_ref() + array() + init() - 2 - mut() + generic(0) + nested();
  r += in_template(T{3}) - 6;
  r += call(init) - 2;
  return r;
}
