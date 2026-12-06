// CHECKS: x-value p-value
#include "../coverage-checks.h"
// A qualified name looked up after a class with an anonymous union member of the same name
// (`ic<int>::value` after `union { U value; };`) reads that member only with its enclosing
// member declaration, so item analysis does not cycle ([class.union.anon], [basic.lookup.qual]).
struct B {
  virtual ~B() {}
  virtual void d() noexcept {}
};
template <class U> class blk final : public B {
  union { U value; };
private:
  void d() noexcept override {}
};
struct plain {
  union { int value; };
};
template <class T> struct ic { static constexpr bool value = true; };
constexpr bool f() { return ic<int>::value; }
static_assert(f());
bool x = ic<long>::value;
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  plain p{};
  p.value = 3;
  checks.check("x-value", bool(x));
  checks.check("p-value", bool(p.value == 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
