// #2140, [expr.const] (P2280): an object or reference whose lifetime began outside the constant
// evaluation and that is not usable in constant expressions is a specific object whose dynamic
// type is constexpr-unknown. Its address and its non-virtual constexpr member functions that read
// nothing are usable. libycxx's `unstoppable_token` relies on this.
struct N { constexpr bool stop_possible() const noexcept { return false; } };
struct M { int x = 1; constexpr int one() const { return 1; } };
struct V { virtual constexpr int g() const { return 2; } constexpr int one() const { return 1; } };
struct E : N { int y; };
template <bool B> struct bc { static constexpr bool value = B; };

extern const N tok;
N defined;
extern N mutable_object;
extern const M m;
extern const V v;
extern const E e;
extern const N& ref;
template <class T> extern const T unknown;
struct S { static const N n; };

static_assert(!tok.stop_possible());
static_assert(bc<(!tok.stop_possible())>::value);
static_assert(!defined.stop_possible() && !mutable_object.stop_possible());
static_assert(m.one() == 1);
static_assert(v.one() == 1);
static_assert(!e.stop_possible());
static_assert(!ref.stop_possible());
static_assert(!unknown<N>.stop_possible());
static_assert(!S::n.stop_possible());
static_assert(&tok == &tok && &m != nullptr);
constexpr bool through(const N& n) { return n.stop_possible(); }
static_assert(!through(tok) && !through(ref));

void parameters(const N& r, const M& rm, const V& rv) {
  static_assert(!r.stop_possible());
  static_assert(rm.one() == 1);
  static_assert(rv.one() == 1);
  static_assert(!through(r));
}
