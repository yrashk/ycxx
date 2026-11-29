// #1596: [temp.variadic]/5: unexpanded parameter packs in parenthesized initializers are ill-formed.

struct V {
  V(int);
};

template <class T>
struct Box {
  Box(T);
};

template <class... A>
void f(A... args) {
  V v(args);  //! error
  int x(args);  //! error
  V w(1 + args);  //! error
  Box b(args);  //! error
  auto a(args);  //! error
  auto lam = [y(args)]() { return y; };  //! error
}

template <int... Ns>
constexpr int gv(Ns);  //! error
