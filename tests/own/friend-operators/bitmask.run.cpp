// CHECKS: int b-setf b-flags compute
#include "../coverage-checks.h"
// #1178: the repro of the issue, and ios_base's shape ([class.friend]/6-7, [over.match.oper],
// [basic.lookup.argdep], [bitmask.types]).
// EXIT: 0
struct S {
  enum E : unsigned { a = 1, b = 2 };
  friend constexpr E operator~(E x) noexcept { return E(~unsigned(x)); }
  friend constexpr E& operator|=(E& x, E y) noexcept { return x = E(unsigned(x) | unsigned(y)); }
};

class Base {
 public:
  enum fmt : unsigned { dec = 1, hex = 2, oct = 4 };
  friend constexpr fmt operator&(fmt x, fmt y) noexcept { return fmt(unsigned(x) & unsigned(y)); }
  friend constexpr fmt operator|(fmt x, fmt y) noexcept { return fmt(unsigned(x) | unsigned(y)); }
  friend constexpr fmt operator^(fmt x, fmt y) noexcept { return fmt(unsigned(x) ^ unsigned(y)); }
  friend constexpr fmt operator~(fmt x) noexcept { return fmt(~unsigned(x)); }
  friend constexpr fmt& operator&=(fmt& x, fmt y) noexcept { return x = x & y; }
  friend constexpr fmt& operator|=(fmt& x, fmt y) noexcept { return x = x | y; }
  friend constexpr fmt& operator^=(fmt& x, fmt y) noexcept { return x = x ^ y; }
  Base() {}
  virtual ~Base() {}
  fmt flags() const noexcept { return flags_; }
  fmt setf(fmt f, fmt mask) noexcept {
    fmt old = flags_;
    flags_ &= ~mask;
    flags_ |= f & mask;
    return old;
  }
  void flip(fmt f) noexcept { flags_ ^= f; }

 private:
  fmt flags_ = dec;
};

constexpr Base::fmt compute() noexcept {
  Base::fmt f = Base::dec;
  (f |= Base::hex) |= Base::oct;
  f &= ~Base::hex;
  f ^= Base::dec;
  return f;
}
static_assert(compute() == Base::oct);
static_assert(noexcept(~Base::dec));
static_assert(__is_same(decltype(~Base::dec), Base::fmt));

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S::E e = S::a;
  e |= S::b;
  checks.fail_if("int", (int(~e & 3u)) ? true : false);
  Base b;
  checks.fail_if("b-setf", (b.setf(Base::hex, Base::fmt(7)) != Base::dec || b.flags() != Base::hex) ? true : false);
  b.flip(Base::fmt(6));
  checks.fail_if("b-flags", (b.flags() != Base::oct) ? true : false);
  const int final_status = compute() - Base::oct;
  checks.check("compute", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
