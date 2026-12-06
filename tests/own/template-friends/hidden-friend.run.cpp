// CHECKS: a-value-b a-value-c unwrap-5 unwrap-9 f
#include "../coverage-checks.h"
// [temp.friend], [class.friend]/6-7, [temp.inst]/4: a friend function defined in a class
// template is a separate non-template function for each specialization, defined when the
// specialization is instantiated and found by argument-dependent lookup.
namespace geometry {
template <class T>
class Box {
    T value;

public:
    Box(T v) : value(v) {}

    friend bool operator==(const Box& a, const Box& b) { return a.value == b.value; }
    friend T unwrap(const Box& b) { return b.value + 2; }
};
}

template <class T> struct F { T o; friend bool operator==(const F& a, const F& b) noexcept { return a.o == b.o; } };

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    geometry::Box<int> a(3), b(3), c(4);
    checks.fail_if("a-value-b", (!(a == b)) ? true : false);
    checks.fail_if("a-value-c", (a == c) ? true : false);
    checks.fail_if("unwrap-5", (unwrap(a) != 5) ? true : false);
    geometry::Box<long> d(7);
    checks.fail_if("unwrap-9", (unwrap(d) != 9) ? true : false);
    const int final_status = F<int>{1} == F<int>{1} ? 0 : 5;
    checks.check("f", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
