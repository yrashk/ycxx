// [over.ics.list]/7, [dcl.init.list]/3.5: `{}` for a class parameter with a default constructor is
// a user-defined conversion by that constructor, whatever other constructors, templates included,
// the class has. An explicit default constructor makes the copy-list-initialization ill-formed,
// which std::tuple's and std::pair's implicit-default checks detect (#329).
// EXIT: 0
template <class T>
int take(const T&) {
  return 1;
}

struct Templated {
  int v = 7;
  Templated() = default;
  template <class U>
  Templated(const U&) : v(2) {}
};
template <class C>
struct Generic {
  C c{};
  Generic() {}
  template <class U>
  Generic(U&& u) : c(static_cast<C>(u)) {}
};
struct Explicit {
  explicit Explicit() {}
  template <class U>
  Explicit(const U&) {}
};

template <class T>
concept implicit_default = requires { take<T>({}); };
static_assert(implicit_default<Templated>);
static_assert(implicit_default<Generic<int>>);
static_assert(!implicit_default<Explicit>);

int value(const Templated& t) { return t.v; }

int main() {
  if (take<Templated>({}) != 1 || take<Generic<char>>({}) != 1) return 1;
  if (value({}) != 7) return 2;
  return 0;
}
