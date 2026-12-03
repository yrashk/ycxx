// #1596: [temp.variadic]/5: pack expansion with mismatched pack lengths is ill-formed.

struct V {
  V(int, int);
};

template <class... A>
struct S {
  template <class... B>
  static void f(A... a, B... b) {
    V v((a + b)...);  //! error
  }
};

void g() { S<int, int>::f(1, 2, 3); }
