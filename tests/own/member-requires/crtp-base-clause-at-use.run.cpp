// #2178: a non-template member's requires-clause is not substituted or checked when its class
// is instantiated ([temp.inst]/17), only where the member is used. Here `VI<RV<int>>` is
// instantiated as a base while `RV<int>` is still incomplete: checking `Sized<D>` then would
// find no `begin` and cache `HasB<RV<int>>` as false for the rest of the unit.
// EXIT: 0
template <class X> concept HasB = requires(X& x) { x.begin(); };
template <class X> concept HasS = requires(X& x) { x.size(); };
template <class X> concept Sized = HasB<X> && HasS<X>;
template <class D> struct VI {
  int empty() requires Sized<D> || HasB<D> { return 0; }
};
template <class R> struct RV : VI<RV<R>> { int begin() const { return 0; } };
static_assert(HasB<RV<int>>);
int main() { RV<int> r; return r.empty(); }
