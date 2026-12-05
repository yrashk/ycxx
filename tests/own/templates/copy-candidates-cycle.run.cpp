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

int main() {
  V<unsigned long> a;
  V<unsigned long> b(a);
  if (b.n != 1) return 1;
  if (copies<int>(b) != 2) return 2;
  M<int> m;
  M<int> m2(m);
  if (m2.idx.n != 1) return 3;
  I<char> i;
  I<char> i2 = i;
  if (i2.idx.n != 1) return 4;
  V<int> from_m{M<int>{}};
  V<int> from_i{I<int>{}};
  return from_m.n == 100 && from_i.n == 200 ? 0 : 5;
}
