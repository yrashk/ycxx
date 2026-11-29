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

  alignas(16) struct {
    int v = 17;
  } aligned;
};

static_assert(__is_same(decltype(Complex::first), decltype(Complex::second)));
static_assert(!__is_same(decltype(Complex::first), decltype(Complex::deep)));
static_assert(!__is_same(decltype(Complex::ro_before), decltype(Complex::ro_after)));
static_assert(alignof(Complex) >= 16);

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
  c.bits.lo = 3;
  c.bits.hi = 10;
  const Complex& cr = c;
  cr.mut.n = 8;

  int total = c.ptr->a + c.second.a + c.arr[0].a + c.arr[1].a + c.deep.inner.z + c.deep.overlay.as_short +
              c.encap.get() + decltype(c.encap)::tag() + c.derived.base_val + c.derived.extra +
              int(c.bits.lo) + int(c.bits.hi) + cr.ro_before.k + cr.ro_after.k + cr.mut.n + c.aligned.v;
  // 10 + 20 + 3 + 4 + 5 + 6 + 19 + 8 + 2 + 9 + 3 + 10 + 11 + 13 + 8 + 17 = 148
  return total == 148 ? 0 : 1;
}
