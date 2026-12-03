// [temp.friend]/9, [dcl.decl.general]/4, [over.match.viable]/3: a friend function a class template
// defines may have a trailing requires-clause, read with its parameters in scope. Each
// specialization's friend has its own constraints, checked when overload resolution considers it,
// and the more constrained of two friends with the same parameters is better
// ([over.match.best.general]/2.6).
struct NoEq {
  int v;
};
template <class T> concept four = sizeof(T) == 4;
template <class T> concept aligned_four = four<T> && alignof(T) == 4;
template <class T> concept one = sizeof(T) == 1;

template <class T>
struct Ref {
  T* p;
  friend constexpr bool operator==(Ref x, Ref y) requires requires { *x.p == *y.p; } { return *x.p == *y.p; }
  friend constexpr bool operator==(Ref x, const T& y) requires requires { *x.p == y; } { return *x.p == y; }
  friend constexpr int rank(Ref) requires four<T> { return 4; }
  friend constexpr int rank(Ref) requires aligned_four<T> { return 5; }
  friend constexpr int rank(Ref) requires one<T> { return 1; }
};

template <class T> concept equality = requires(T a) { a == a; };
template <class T> concept ranked = requires(T a) { rank(a); };
static_assert(equality<Ref<int>>);
static_assert(!equality<Ref<NoEq>>);
static_assert(ranked<Ref<int>> && ranked<Ref<char>> && !ranked<Ref<double>>);

constexpr int ia = 2, ib = 2;
static_assert(Ref<const int>{&ia} == Ref<const int>{&ib});
static_assert(Ref<const int>{&ia} == 2);
static_assert(rank(Ref<int>{}) == 5 && rank(Ref<char>{}) == 1);

int main() {
  int a = 1, b = 1, c = 2;
  if (!(Ref<int>{&a} == Ref<int>{&b})) return 1;
  if (Ref<int>{&a} == Ref<int>{&c}) return 2;
  if (!(Ref<int>{&c} == 2)) return 3;
  if (rank(Ref<float>{}) != 5) return 4;
  return 0;
}
