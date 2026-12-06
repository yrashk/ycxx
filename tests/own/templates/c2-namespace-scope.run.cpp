// CHECKS: p-sum p-diff norm1 t-get q-diff
#include "../coverage-checks.h"
// ζ c2 (#88): class templates declared in a named namespace and in a nested one, named with
// qualified template-ids (geo::Point<int>, geo::detail::Tag<3>) and after a using-declaration;
// a member defined outside the class within its namespace, and one defined at global scope with
// a qualified name ([temp.class], [temp.names], [namespace.def], [namespace.udecl],
// [temp.mem.func]).
// EXIT: 0
namespace geo {
  template<class T>
  struct Point {
    T x;
    T y;
    T sum() const;
    T diff() const;
  };

  template<class T>
  T Point<T>::sum() const { return x + y; }

  namespace detail {
    template<int N>
    struct Tag {
      int get() const { return N; }
    };
  }
}

template<class T>
T geo::Point<T>::diff() const { return x - y; }

int norm1(const geo::Point<int>& p) { return p.sum(); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  geo::Point<int> p{3, 4};
  checks.fail_if("p-sum", (p.sum() != 7) ? true : false);
  checks.fail_if("p-diff", (p.diff() != -1) ? true : false);
  checks.fail_if("norm1", (norm1(p) != 7) ? true : false);
  geo::detail::Tag<3> t{};
  checks.fail_if("t-get", (t.get() != 3) ? true : false);
  using geo::Point;
  Point<long> q{10L, 4L};
  checks.fail_if("q-diff", (q.diff() != 6L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
