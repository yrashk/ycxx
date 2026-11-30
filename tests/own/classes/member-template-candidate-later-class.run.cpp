// A defaulted copy assignment resolves a member's assignment, whose candidates include a
// constrained assignment template. Finding that template's declarations reads only its own
// class's members, not the `operator=` of a class whose head is being analysed (F, which asked)
// or of a class whose base is still incomplete (O::G, defined out of class). This is the shape of
// libycxx's `error_code`, `system_error` and `ios_base::failure` (ios.hpp, #1835)
// ([class.mem.general], [class.copy.assign], [over.match.funcs]).
template <class T> concept never = false;
struct C {
  int v = 1;
  template <class E> requires never<E> C& operator=(E) { return *this; }
};
struct S {
  C c;
  S& operator=(const S&) noexcept = default;
};
struct F : S {
  F& operator=(const F&) noexcept = default;
};
struct O { struct G; };
struct O::G : S {
  G& operator=(const G&) noexcept = default;
};
int main() {
  F a, b;
  b.c.v = 2;
  a = b;
  O::G g, h;
  h.c.v = 3;
  g = h;
  return a.c.v + g.c.v == 5 ? 0 : 1;
}
