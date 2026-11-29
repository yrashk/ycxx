// #1793: inside a class template, an unqualified name that finds a member of a non-dependent
// base is bound at the definition ([temp.res.general], [class.member.lookup]). A non-static
// member takes the implicit `(*this).` ([class.mfct.non.static]/2), in member functions,
// default member initializers and out-of-class member definitions alike.
// EXIT: 0
struct Base {
  int s = 7;
  int load() const { return s; }
  void store(int v) { s = v; }
  int over(int) const { return 1; }
  int over(long) const { return 2; }
  int over(int, int) { return 3; }
  static int st() { return 40; }
  static int sv;
protected:
  int ex = 0;
};
int Base::sv = 2;

template <class T> struct D : Base {
  // A non-aggregate: an aggregate's non-constant default member initializer is #118.
  D() {}
  int n = load() + 1;
  int k = s * 2;
  int r() const { return load() + ex; }
  void w(T v) { store(v); ex = 1; }
  int ov() { return over(0) + over(0L) + over(1, 2); }
  int cov() const { return over(0) + over(0L); }
  static int sf() { return st() + sv; }
  int lambda() { return [this] { return load() + s; }(); }
  int out() const;
  void outw();
};
template <class T> int D<T>::out() const { return load() * 10 + ex; }
template <class T> void D<T>::outw() { store(9); ex = 3; }

// Base is reached through the non-dependent base D<int>.
template <class T> struct D2 : D<int> {
  int g() const { return load() + s + r(); }
};
// Through a dependent base, only a qualified or `this->` name finds it.
template <class T> struct Mid : Base { T t{}; };
template <class T> struct E : Mid<T> {
  int g() const { return this->load() + Mid<T>::s; }
};

int main() {
  D<int> d;
  if (d.n != 8 || d.k != 14) return 1;
  if (d.r() != 7) return 2;
  d.w(5);
  if (d.r() != 6 || d.s != 5) return 3;
  if (d.ov() != 6 || d.cov() != 3) return 4;
  if (D<int>::sf() != 42) return 5;
  if (d.lambda() != 10) return 6;
  if (d.out() != 51) return 7;
  d.outw();
  if (d.out() != 93) return 8;
  D2<long> d2;
  if (d2.g() != 21) return 9;
  E<int> e;
  if (e.g() != 14) return 10;
  return 0;
}
