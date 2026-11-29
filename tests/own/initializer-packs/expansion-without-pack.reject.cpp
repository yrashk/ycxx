// #1596: [temp.variadic]/5: pack expansion pattern without any parameter pack is ill-formed.

struct V {
  V(int);
};

template <class... A>
void f(A...) {
  V v((1)...);  //! error
  int x((1)...);  //! error
}

template <int... Ns>
constexpr int gv((1)...);  //! error
