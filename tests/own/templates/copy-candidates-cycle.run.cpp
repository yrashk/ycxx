// CHECKS: b-n copies m2-idx-n i2-idx-n from-m-n
#include "../coverage-checks.h"
// [temp.inst]/9, [class.copy.ctor]/10: copying `V<unsigned long>` with `V(const V&)` needs no
// user-defined conversion, so the candidates `V(const M<unsigned long>&)` and
// `V(const I<unsigned long>&)` cannot be selected and need not be instantiated. Here they must
// not be: `M` and `I` derive from `B<unsigned long>`, whose defaulted copy constructor copies a
// `V<unsigned long>` while `B<unsigned long>` is being instantiated. libycxx's <valarray> has this
// shape (#2533: `valarray(const mask_array<T>&)`, `mask_array<T> : __valarray_indexed<T>`, which holds a
// `valarray<size_t>`).
template <class T> class M;
template <class T> class I;
template <class T> class V {
public:
  V() = default;
  V(const V& o) : n(o.n + 1) {}
  V(const M<T>&) : n(100) {}
  V(const I<T>&) : n(200) {}
  int n = 0;
};
template <class T> class B {
public:
  B() = default;
  B(const B&) = default;
  ~B() = default;
  B& operator=(const B&) = delete;
  V<unsigned long> idx;
};
template <class T> class M : public B<T> {
public:
  M() = default;
  M(const M&) = default;
};
template <class T> class I : public B<T> {
public:
  I() = default;
  I(const I&) = default;
};

template <class T> int copies(const V<unsigned long>& v) {
  V<unsigned long> c(v);  // non-dependent: resolved in the definition
  return c.n;
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  V<unsigned long> a;
  V<unsigned long> b(a);
  checks.fail_if("b-n", (b.n != 1) ? true : false);
  checks.fail_if("copies", (copies<int>(b) != 2) ? true : false);
  M<int> m;
  M<int> m2(m);
  checks.fail_if("m2-idx-n", (m2.idx.n != 1) ? true : false);
  I<char> i;
  I<char> i2 = i;
  checks.fail_if("i2-idx-n", (i2.idx.n != 1) ? true : false);
  V<int> from_m{M<int>{}};
  V<int> from_i{I<int>{}};
  const int final_status = from_m.n == 100 && from_i.n == 200 ? 0 : 5;
  checks.check("from-m-n", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
