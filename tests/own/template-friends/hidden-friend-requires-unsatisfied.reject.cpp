// [over.match.viable]/3: a friend whose constraints the specialization does not satisfy is not a
// candidate.
struct NoEq {
  int v;
};
template <class T>
struct Ref {
  T v;
  friend bool operator==(Ref x, Ref y) requires requires { x.v == y.v; } { return x.v == y.v; }
};
int main() { return Ref<NoEq>{} == Ref<NoEq>{}; } //! error
