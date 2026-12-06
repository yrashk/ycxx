// CHECKS: scaled-15 scaled-10 add-8 add-1
#include "../coverage-checks.h"
// [temp.friend]/1, [class.friend]/6-7: a friend function template defined in a class, or in a
// class template, is a function template of the class's namespace that only argument-dependent
// lookup finds; its specializations are deduced and instantiated as any function template's.
namespace ops {
class Meter {
    int raw;

public:
    constexpr Meter(int r) : raw(r) {}

    template <class T>
    friend constexpr int scaled(const Meter& m, T factor) { return m.raw * int(factor); }
};

template <class U>
class Box {
    U u;

public:
    constexpr Box(U v) : u(v) {}

    template <class T>
    friend constexpr U add(const Box& b, T t) noexcept { return b.u + U(t); }
};
}

static_assert(scaled(ops::Meter(3), 2) == 6);
static_assert(add(ops::Box<int>(4), 1L) == 5);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    ops::Meter m(5);
    checks.fail_if("scaled-15", (scaled(m, 3) != 15) ? true : false);
    checks.fail_if("scaled-10", (scaled(m, 2.0) != 10) ? true : false);
    ops::Box<long> b(7);
    checks.fail_if("add-8", (add(b, 1) != 8) ? true : false);
    checks.fail_if("add-1", (add(ops::Box<int>(1), 'a' - 'a') != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
