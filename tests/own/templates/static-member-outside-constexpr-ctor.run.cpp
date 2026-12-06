// CHECKS: facet facet-3 facet-3-2 facet-0
#include "../coverage-checks.h"
// #256: a static data member of class type with a constexpr default constructor and a mutable
// member, as `locale::id num_put<C, O>::id;` is ([locale.id]): constant-initialized
// ([basic.start.static]/2), and writable.
// EXIT: 0
struct Id {
  constexpr Id() noexcept {}
  Id(const Id&) = delete;
  unsigned long get() const { return index ? index : (index = 3); }
  mutable unsigned long index = 0;
};
template <class C, class I> struct Facet { static Id id; };
template <class C, class I> Id Facet<C, I>::id;
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("facet", bool(Facet<char, int*>::id.index != 0));
  checks.check("facet-3", bool(Facet<char, int*>::id.get() == 3));
  checks.check("facet-3-2", bool(Facet<char, int*>::id.index == 3));
  checks.check("facet-0", bool(Facet<int, int*>::id.index == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
