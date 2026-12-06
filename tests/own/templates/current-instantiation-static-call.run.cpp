// CHECKS: run-int v
#include "../coverage-checks.h"
// A call of a static member function of the current instantiation is value-dependent
// ([temp.dep.constexpr]/2, [temp.dep.type]), even when the member's body depends on nothing: an
// explicit specialization can define the member differently ([temp.expl.spec]; using one in a
// constant expression is #1684). The template's definition evaluates no such `if constexpr`
// condition, constant initializer or `static_assert`; each instantiation does ([stmt.if]/2,
// [temp.res]). libycxx's `vector::__relocate` has the shape of `relocate` (#468). GCC 16.2 and
// Clang 23.1.5 agree.
// EXIT: 0
struct B {
  static constexpr bool base_flag() { return true; }
};

template <class T>
struct V : B {
  static constexpr bool bitwise() { return sizeof(T) > 1; }
  static consteval bool immediate() { return sizeof(T) > 2; }
  static constexpr bool fixed() { return true; }
  static constexpr int over() { return 1; }
  static constexpr int over(int x) { return x; }
  template <class U> static constexpr bool tmpl() { return sizeof(U) == sizeof(T); }
  struct N {
    static constexpr bool nested() { return sizeof(T) == 4; }
    constexpr int inner() {
      if constexpr (bitwise()) return 1;  // the enclosing class's member
      return 2;
    }
  };

  constexpr int relocate() {
    if constexpr (bitwise()) {
      if !consteval { return 1; }
    }
    return 2;
  }
  constexpr int imm() {
    if constexpr (immediate()) return 1;
    return 2;
  }
  constexpr int fix() {
    if constexpr (fixed()) return 1;
    return 2;
  }
  constexpr int ov() {
    if constexpr (over() + over(2) == 3) return 1;
    return 2;
  }
  constexpr int tm() {
    if constexpr (tmpl<int>()) return 1;
    return 2;
  }
  constexpr int nest() {
    if constexpr (N::nested()) return 1;
    return 2;
  }
  constexpr int base() {
    if constexpr (base_flag()) return 1;  // a member of a non-dependent base: not dependent
    return 2;
  }
  static constexpr int local() {
    constexpr bool b = bitwise();
    static_assert(b == (sizeof(T) > 1));
    static_assert(bitwise() == (sizeof(T) > 1));
    return b ? 1 : 2;
  }
  constexpr bool through_object() const {
    V copy{};
    return copy.bitwise();
  }
};

static_assert(V<int>().relocate() == 2);  // constant evaluation takes the `if consteval` edge
static_assert(V<char>().relocate() == 2);
static_assert(V<int>().imm() == 1);
static_assert(V<short>().imm() == 2);
static_assert(V<int>().fix() == 1);
static_assert(V<char>().fix() == 1);
static_assert(V<int>().ov() == 1);
static_assert(V<int>().tm() == 1);
static_assert(V<char>().tm() == 2);
static_assert(V<int>().nest() == 1);
static_assert(V<char>().nest() == 2);
static_assert(V<int>::N().inner() == 1);
static_assert(V<char>::N().inner() == 2);
static_assert(V<char>().base() == 1);
static_assert(V<int>::local() == 1);
static_assert(V<char>::local() == 2);
static_assert(V<int>().through_object());
static_assert(!V<char>().through_object());

int run_int() { return V<int>().relocate(); }
int run_char() { return V<char>().relocate(); }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("run-int", (run_int() != 1 || run_char() != 2) ? true : false);
  checks.fail_if("v", (V<char>().fix() != 1 || V<long>().ov() != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
