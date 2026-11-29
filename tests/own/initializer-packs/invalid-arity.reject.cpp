// #1596: [dcl.init.general], [dcl.ref]/5, [dcl.type.auto.deduct]:
// Invalid expanded arity in parenthesized initializers.

struct Agg {
  int a, b;
};

template <class... A>
void bad_scalar(A... args) {
  int x(args...);  //! error
}

template <class... A>
void bad_ref(A&... args) {
  int& r(args...);  //! error
}

template <class... A>
void bad_auto(A... args) {
  auto x(args...);  //! error
}

template <class... A>
void bad_auto_multi(A... args) {
  auto x(args..., 1);  //! error
}

template <class... A>
void bad_agg(A... args) {
  Agg a(args...);  //! error
}

template <class... A>
int bad_closure(A... args) {
  int k = 7;
  auto lam = [k]() { return k; };
  using L = decltype(lam);
  L l2(args...);  //! error
  return l2();
}

void g() {
  int n = 1, m = 2;
  bad_scalar(1, 2);
  bad_ref();
  bad_ref(n, m);
  bad_auto();
  bad_auto(1, 2);
  bad_agg(1, 2, 3);
  bad_closure();
}
