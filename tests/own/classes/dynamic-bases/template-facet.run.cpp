// CHECKS: test-1 test-mine static-cast destroyed
#include "../../coverage-checks.h"
// #1154 [temp.inst], Itanium C++ ABI §2.5.2, §5.2.3: a class template specialization with a
// keyless dynamic base and an empty nonpolymorphic one, as libycxx's
// `ctype : public locale::facet, public ctype_base`: weak tables, virtual calls through the
// facet, and the empty base at offset zero beside the primary base.
// EXIT: 0

int destroyed;

struct Facet {
  explicit Facet(int refs = 0) noexcept : refs(refs) {}
  virtual ~Facet() { ++destroyed; }
  int refs;
};
struct CtypeBase {
  using mask = unsigned short;
  static constexpr mask space = 1, digit = 2;
};
template <class Char> class Ctype : public Facet, public CtypeBase {
public:
  explicit Ctype(int refs = 0) : Facet(refs) {}
  bool is(mask m, Char c) const { return do_is(m, c); }
  ~Ctype() override { destroyed += 10; }
protected:
  virtual bool do_is(mask m, Char c) const { return (m & space) ? c == ' ' : (m & digit) ? c >= '0' && c <= '9' : false; }
};
struct Mine : Ctype<char> {
  bool do_is(mask, char c) const override { return c == 'x'; }
};

static_assert(sizeof(Ctype<char>) == 16);

bool test(const Ctype<char>& ct, char c) { return ct.is(CtypeBase::digit, c); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Ctype<char> ct(1);
    checks.fail_if("test-1", (!test(ct, '7') || test(ct, 'a') || !ct.is(CtypeBase::space, ' ') || ct.refs != 1) ? true : false);
    Mine mine;
    checks.fail_if("test-mine", (!test(mine, 'x') || test(mine, '7')) ? true : false);
    const CtypeBase& base = ct;
    checks.fail_if("static-cast", (static_cast<const void*>(&base) != static_cast<const void*>(&ct)) ? true : false);
  }
  checks.fail_if("destroyed", (destroyed != 22) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
