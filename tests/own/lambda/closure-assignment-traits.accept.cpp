// #3715, [expr.prim.lambda.closure]/13, [class.copy.assign]/7, [meta.unary.prop]: a closure
// type with a lambda-capture has a deleted copy assignment operator and no move assignment, so
// every assignability trait is false for it; a captureless one (generic too) has defaulted,
// trivial copy and move assignments. Its copy and move constructors and its destructor are
// still there. A class with a const member has a deleted copy assignment as well.
struct Owner {
  Owner() {}
  Owner(const Owner&) {}
  Owner& operator=(const Owner&) { return *this; }
  ~Owner() {}
};
struct Fixed {
  const int x;
};

#define CAPTURING(T)                                                                    \
  static_assert(!__is_assignable(T&, T&&));                                             \
  static_assert(!__is_assignable(T&, const T&));                                        \
  static_assert(!__is_assignable(T&, T&));                                              \
  static_assert(!__is_assignable(T, T));                                                \
  static_assert(!__is_trivially_assignable(T&, T&&));                                   \
  static_assert(!__is_trivially_assignable(T&, const T&));                              \
  static_assert(!__is_nothrow_assignable(T&, T&&));                                     \
  static_assert(!__is_nothrow_assignable(T&, const T&));                                \
  static_assert(__is_constructible(T, T));                                              \
  static_assert(__is_constructible(T, const T&));                                       \
  static_assert(!__is_constructible(T));                                                \
  static_assert(__is_destructible(T));

#define CAPTURELESS(T)                                                                  \
  static_assert(__is_assignable(T&, T&&));                                              \
  static_assert(__is_assignable(T&, const T&));                                         \
  static_assert(__is_assignable(T, T));                                                 \
  static_assert(!__is_assignable(const T&, const T&));                                  \
  static_assert(__is_trivially_assignable(T&, T&&));                                    \
  static_assert(__is_trivially_assignable(T&, const T&));                               \
  static_assert(__is_nothrow_assignable(T&, T&&));                                      \
  static_assert(__is_nothrow_assignable(T&, const T&));                                 \
  static_assert(__is_constructible(T));                                                 \
  static_assert(__is_trivially_constructible(T, const T&));

int main() {
  int x = 0;
  Owner owner;
  auto by_reference = [&] { x = 1; };
  auto by_copy = [x] { return x; };
  auto by_mutable_copy = [x]() mutable { return ++x; };
  auto init_capture = [y = x] { return y; };
  auto generic_capturing = [&](auto a) { return a + x; };
  auto class_capture = [owner] { (void)owner; };
  auto captureless = [] { return 2; };
  auto generic = [](auto a) { return a; };
  CAPTURING(decltype(by_reference))
  CAPTURING(decltype(by_copy))
  CAPTURING(decltype(by_mutable_copy))
  CAPTURING(decltype(init_capture))
  CAPTURING(decltype(generic_capturing))
  CAPTURING(decltype(class_capture))
  CAPTURELESS(decltype(captureless))
  CAPTURELESS(decltype(generic))
  static_assert(__is_trivially_constructible(decltype(by_reference), const decltype(by_reference)&));
  static_assert(__is_nothrow_constructible(decltype(by_reference), decltype(by_reference)&&));
  static_assert(__is_trivially_destructible(decltype(by_reference)));
  static_assert(!__is_trivially_constructible(decltype(class_capture), const decltype(class_capture)&));
  static_assert(!__is_nothrow_constructible(decltype(class_capture), const decltype(class_capture)&));
  static_assert(!__is_trivially_destructible(decltype(class_capture)));
  static_assert(__is_nothrow_destructible(decltype(class_capture)));
  static_assert(!__is_assignable(decltype(captureless)&, decltype(by_reference)&));
  static_assert(!__is_assignable(Fixed&, const Fixed&));
  static_assert(!__is_assignable(Fixed&, Fixed&&));
  static_assert(!__is_trivially_assignable(Fixed&, const Fixed&));
  static_assert(!__is_nothrow_assignable(Fixed&, Fixed&&));
  by_reference();
  return x - 1 + captureless() - 2 + by_copy() + init_capture() + by_mutable_copy() - 1 + generic(0) +
         generic_capturing(0) - 1;
}
