// CHECKS: a-payload b-payload c-payload d-payload e-payload f-payload g-payload
#include "../coverage-checks.h"
// #1876 [expr.cond]/4.3.1, [stmt.return]/2, [class.copy.ctor]/1
// A const class lvalue and a class prvalue: the lvalue is copied into a `const T` prvalue.
template <class A, class B>
constexpr bool same = false;
template <class A>
constexpr bool same<A, A> = true;

int copies;

struct Counted {
  int payload;
  explicit Counted(int value) noexcept : payload(value) {}
  Counted() noexcept : payload(-1) {}
  Counted(const Counted& other) noexcept : payload(other.payload) { ++copies; }
};

const Counted make_const(int v) noexcept { return Counted{v}; }

bool flag;
const Counted kept{5};
Counted plain{6};
static_assert(same<decltype(flag ? kept : Counted{1}), const Counted>);
static_assert(same<decltype(flag ? Counted{1} : kept), const Counted>);
static_assert(same<decltype(flag ? plain : make_const(1)), const Counted>);
static_assert(same<decltype(flag ? kept : make_const(1)), const Counted>);

// cmath_fp.hpp's __wide_shr: a const reference parameter or a call.
template <int N>
Counted shifted(const Counted& x, int s) noexcept {
  return s == 0 ? x : Counted{x.payload + s * N};
}

// format_base.hpp's basic_format_args::get: an element through a pointer to const, or a default.
struct Args {
  int size;
  const Counted* data;
  Counted get(int i) const noexcept { return i < size ? data[i] : Counted(); }
};

Counted either(bool b, const Counted& c) noexcept { return b ? make_const(7) : c; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Counted a = shifted<10>(kept, 0);
  checks.fail_if("a-payload", (a.payload != 5 || copies != 1) ? true : false);
  Counted b = shifted<10>(kept, 2);
  checks.fail_if("b-payload", (b.payload != 25 || copies != 1) ? true : false);
  const Counted arr[] = {Counted{3}, Counted{4}};
  Args args{2, arr};
  Counted c = args.get(1);
  checks.fail_if("c-payload", (c.payload != 4 || copies != 2) ? true : false);
  Counted d = args.get(2);
  checks.fail_if("d-payload", (d.payload != -1 || copies != 2) ? true : false);
  Counted e = either(false, plain);
  checks.fail_if("e-payload", (e.payload != 6 || copies != 3) ? true : false);
  Counted f = either(true, plain);
  checks.fail_if("f-payload", (f.payload != 7 || copies != 3) ? true : false);
  Counted g = flag ? kept : Counted{8};
  checks.fail_if("g-payload", (g.payload != 8 || copies != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
