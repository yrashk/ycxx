// CHECKS: free-use shelf-traits
#include "../coverage-checks.h"
// [dcl.type.elab]/3, [basic.scope.pdecl]/7: `class-key identifier` naming no visible class in a
// template argument of a parameter type declares the class in the nearest enclosing namespace,
// also in a member-declaration (#1246). The pinned pointer_traits<T*>::pointer_to shape (#776).
// EXIT: 0
template <class A, class B> struct Pair {};
template <bool B, class T, class F> struct pick { using type = T; };
template <class T, class F> struct pick<false, T, F> { using type = F; };
template <class T> constexpr bool is_void_v = false;
template <> constexpr bool is_void_v<void> = true;

int free_use(Pair<struct free_tag, int>&) { return 1; }

namespace shelf {
struct Plain {
  static int use(Pair<struct plain_tag, int>&) { return 2; }
};
template <class T> struct Box {
  static int use(Pair<struct box_tag, T>&) { return 3; }
};
template <class P> struct traits;
template <class T> struct traits<T*> {
  static constexpr T* pointer_to(typename pick<is_void_v<T>, struct nat, T>::type& r) noexcept
    requires(!is_void_v<T>)
  {
    return __builtin_addressof(r);
  }
};
// Defined later, the same namespace classes.
struct plain_tag {};
struct box_tag {};
}  // namespace shelf
struct free_tag {};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Pair<free_tag, int> f;
  Pair<shelf::plain_tag, int> p;
  Pair<shelf::box_tag, long> b;
  int x = 4;
  checks.fail_if("free-use", (free_use(f) + shelf::Plain::use(p) + shelf::Box<long>::use(b) != 6) ? true : false);
  checks.fail_if("shelf-traits", (shelf::traits<int*>::pointer_to(x) != &x) ? true : false);
  shelf::traits<void*> v;
  (void)v;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
