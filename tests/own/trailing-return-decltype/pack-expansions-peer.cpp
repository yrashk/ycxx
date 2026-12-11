// The oracle's side of pack-expansions.run.cpp: the declarations alone, so these calls name the
// test's specializations.
int h();
int h(int);
int h(int, long);
struct S {
  int m(int);
  int m(int, int);
  static int one(int v);
};

template <class... A> auto call(A... a) -> decltype(h(a...));
template <class... A> auto member(S s, A... a) -> decltype(s.m(a...));
template <class T, class... A> auto later(T t, A... a) -> decltype(t.m(a..., 1));
template <class... A> auto resolved(A... a) -> decltype(S::one(a...));

int peer() {
  S s;
  return call() + call(1) + call(1, 2L) + member(s, 1) + member(s, 1, 2) + later(s) + later(s, 2) + resolved(5);
}
