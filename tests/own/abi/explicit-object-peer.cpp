// The other side of explicit-object.run.cpp, compiled by Clang: declarations only.
struct S {
  int v;
  int get(this const S& self);
  int add(this S self, int x);
  int operator-(this const S& self);
  int operator+(this const S& self, int x);
  template <class Self> int kind(this Self&& self);
  template <class T> int operator*(this const S& self, T x);
  template <class T> int operator/(T x) const;
};

int peer() {
  S s{5};
  int (*get)(const S&) = &S::get;
  if (s.get() != 5 || get(s) != 5 || s.add(2) != 7) return 11;
  if (-s != -5 || s + 1 != 6) return 12;
  if (s.kind() != 105 || S{6}.kind() != 206) return 13;
  if (s * 2 != 10 || s / 5 != 1) return 14;
  return 0;
}
