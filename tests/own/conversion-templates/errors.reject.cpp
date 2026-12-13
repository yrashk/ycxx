// #340 item 3: copy-initialization through conversion function templates fails when no candidate
// is viable: a constraint that is not satisfied removes it ([over.match.viable]/3), the object's
// value category must fit its ref-qualifier ([over.match.funcs.general]/5), in a cast too
// ([expr.static.cast]/4); and when two remain that neither beats ([over.match.best.general]/2).
// Explicit conversion function templates: tests/own/explicit-conversions/explicit-specifier.*.
template <class T> struct R {
  T t;
};
struct C {
  template <class T> requires (sizeof(T) == 1) operator T() const { return T(); }
};
struct L {
  template <class T> operator R<T>() & { return {}; }
};
struct Q {
  template <class T> operator T() && { return T(); }
};
struct A {
  template <class T> operator T() const { return T(); }
  template <class T> operator const T&() const { static T t; return t; }
};
int main() {
  C c;
  char ok = c;
  int bad = c; //! error
  R<int> b = L{}; //! error
  Q q;
  int z = static_cast<int>(q); //! error
  int w = static_cast<int>(Q{});
  A x;
  int amb = x; //! error
  return ok + z + w;
}
