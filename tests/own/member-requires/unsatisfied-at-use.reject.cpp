// #2178: a member whose clause is checked only at its use is still rejected there when it is
// not satisfied ([over.match.viable]/3), and the result is per specialization.
template <class X> concept HasB = requires(X& x) { x.begin(); };
template <class D> struct VI {
  int empty() requires HasB<D> { return 0; }
};
template <class R> struct RV : VI<RV<R>> { int begin() const { return 0; } };
struct NoB : VI<NoB> {};
int main() {
  RV<int> r;
  NoB n;
  return r.empty() + n.empty(); //! error
}
