// [temp.deduct.guide], [over.match.class.deduct], [temp.arg.nontype], [expr.cond]: a deduction
// guide whose result has a value-dependent conditional template argument (#1781): integral and
// enumeration alternatives, a concept-id or a disjunction of concept-ids over dependent `decltype`
// aliases as the condition, as libycxx's `ranges::subrange` guide has (ranges_subrange.hpp).
// EXIT: 0
template <class T> concept Four = sizeof(T) == 4;

template <class T, int k> struct S { S(T) {} int v = k; };
template <class T> S(T) -> S<T, Four<T> ? 1 : 2>;

enum class kind : bool { unsized, sized };
template <class I, kind k = kind::unsized> struct E { E(I) {} kind v = k; };
template <class R> E(R) -> E<R, Four<R> ? kind::sized : kind::unsized>;

enum plain { small, large };
template <class I, plain p = small> struct U { U(I) {} plain v = p; };
template <class R> U(R) -> U<R, Four<R> ? large : small>;

// The subrange shape: iterator and sentinel aliases of a `decltype`, and a disjunction.
template <class R> using iterator_t = decltype(static_cast<R&>(*static_cast<R*>(nullptr)).begin());
template <class R> using sentinel_t = decltype(static_cast<R&>(*static_cast<R*>(nullptr)).end());
template <class R> concept range = requires(R& r) { r.begin(); r.end(); };
template <class R> concept sized_range = range<R> && requires(R& r) { r.size(); };
template <class S, class I> concept sized_sentinel_for = requires(const S& s, const I& i) { s - i; };
template <class I, class S = I, kind K = sized_sentinel_for<S, I> ? kind::sized : kind::unsized>
struct sub {
  I b;
  S e;
  template <class R> sub(R& r) : b(r.begin()), e(r.end()) {}
  kind k = K;
};
template <range R>
sub(R&) -> sub<iterator_t<R>, sentinel_t<R>,
               (sized_range<R> || sized_sentinel_for<sentinel_t<R>, iterator_t<R>>) ? kind::sized : kind::unsized>;

struct Pointers {
  int* p;
  int* begin() { return p; }
  int* end() { return p + 1; }
};
struct Sized {
  struct It {
    int* p;
    It& operator++() { return *this; }
    int& operator*() { return *p; }
    bool operator==(const It&) const = default;
  };
  int* p;
  It begin() { return {p}; }
  It end() { return {p}; }
  int size() { return 1; }
};
struct Unsized {
  Sized::It b;
  Sized::It begin() { return b; }
  Sized::It end() { return b; }
};

int main() {
  int x = 0;
  S a(1);
  S b('c');
  E c(1);
  E d('c');
  U e(1);
  U f('c');
  Pointers p{&x};
  Sized s{&x};
  Unsized u{{&x}};
  sub g(p);
  sub h(s);
  sub i(u);
  if (a.v != 1 || b.v != 2) return 1;
  if (c.v != kind::sized || d.v != kind::unsized) return 2;
  if (e.v != large || f.v != small) return 3;
  if (g.k != kind::sized || h.k != kind::sized || i.k != kind::unsized) return 4;
  return 0;
}
