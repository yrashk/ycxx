// CHECKS: unnamed-member-declarators nested-unnamed-struct nested-unnamed-union
// CHECKS: encapsulated-member unnamed-derived-member nested-base-members bit-fields
// CHECKS: const-qualifier-placement mutable-member aligned-member constexpr-method
// CHECKS: member-template static-lambda-factory consteval-method
#include "../../coverage-checks.h"
// Named data members with unnamed nested struct/class/union types: multi-declarators,
// deeper nesting, member functions, access control, inheritance, bit-fields, qualifiers, and alignment.

struct Base {
  int base_val;
};

struct Complex {
private:
  static constexpr int secret = 7;

public:
  struct {
    int a;
  } first, second, arr[2], *ptr;

  struct {
    struct {
      int z;
    } inner;
    union {
      int as_int;
      short as_short;
    } overlay;
  } deep;

  class {
    int hidden;

  public:
    int get() const { return hidden + secret; }
    static int tag() { return secret + 1; }
    void set(int v) { hidden = v; }
  } encap;

  struct : Base {
    int extra;
  } derived;

  struct {
    unsigned lo : 4;
    unsigned hi : 4;
  } bits;

  const struct {
    int k = 11;
  } ro_before;

  struct {
    int k = 13;
  } const ro_after;

  mutable struct {
    int n = 5;
  } mut;

  static constexpr int align_k = 16;
  struct InnerBase {
    int inner_base;
  };
  struct : InnerBase {
    int sub;
  } nested_derived;

  alignas(align_k) struct {
    int v = 17;
  } aligned;

  struct {
    int x;
    constexpr int get() const { return x; }
    static constexpr int forty_two() { return 42; }
    static consteval int seven() { return 7; }
    template <class T>
    T id(T v) const {
      return v;
    }
    static auto make_id() {
      return [](auto v) { return v; };
    }
  } methods;
};

struct LayoutRef {
  int v;
};

struct AlignedLayout {
  char tag;
  alignas(16) struct {
    int v;
  } aligned;
};

static_assert(__is_same(decltype(Complex::first), decltype(Complex::second)));
static_assert(!__is_same(decltype(Complex::first), decltype(Complex::deep)));
static_assert(!__is_same(decltype(Complex::ro_before), decltype(Complex::ro_after)));
static_assert(alignof(Complex) >= 16);
static_assert(__builtin_offsetof(AlignedLayout, aligned) == 16);
static_assert(__is_layout_compatible(LayoutRef, decltype(AlignedLayout::aligned)));
constexpr AlignedLayout al{'a', {42}};
static_assert(al.aligned.v == 42);
static_assert(decltype(Complex::methods)::forty_two() == 42);
static_assert(decltype(Complex::methods)::seven() == 7);

int main() {
  Complex c{};
  c.first.a = 10;
  c.second.a = 20;
  c.arr[0].a = 3;
  c.arr[1].a = 4;
  c.ptr = &c.first;
  c.deep.inner.z = 5;
  c.deep.overlay.as_short = 6;
  c.encap.set(12);
  c.derived.base_val = 2;
  c.derived.extra = 9;
  c.nested_derived.inner_base = 1;
  c.nested_derived.sub = 2;
  c.bits.lo = 3;
  c.bits.hi = 10;
  c.methods.x = 6;
  const Complex& cr = c;
  cr.mut.n = 8;

  ycxx_test::Checks<14> checks;
  checks.check("unnamed-member-declarators", c.ptr->a == 10 && c.second.a == 20 && c.arr[0].a == 3 && c.arr[1].a == 4);
  checks.check("nested-unnamed-struct", c.deep.inner.z == 5);
  checks.check("nested-unnamed-union", c.deep.overlay.as_short == 6);
  checks.check("encapsulated-member", c.encap.get() == 19 && decltype(c.encap)::tag() == 8);
  checks.check("unnamed-derived-member", c.derived.base_val == 2 && c.derived.extra == 9);
  checks.check("nested-base-members", c.nested_derived.inner_base == 1 && c.nested_derived.sub == 2);
  checks.check("bit-fields", int(c.bits.lo) == 3 && int(c.bits.hi) == 10);
  checks.check("const-qualifier-placement", cr.ro_before.k == 11 && cr.ro_after.k == 13);
  checks.check("mutable-member", cr.mut.n == 8);
  checks.check("aligned-member", c.aligned.v == 17);
  checks.check("constexpr-method", c.methods.get() == 6);
  checks.check("member-template", c.methods.id(4) == 4);
  checks.check("static-lambda-factory", decltype(c.methods)::make_id()(5) == 5);
  checks.check("consteval-method", decltype(c.methods)::seven() == 7);
  checks.report();
  return checks.passed() ? 0 : 1;
}
