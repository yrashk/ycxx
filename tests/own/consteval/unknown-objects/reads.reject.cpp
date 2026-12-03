// #2140, [expr.const] (P2280): an object or reference of unknown value stays unreadable, and its
// constexpr-unknown dynamic type rules out a virtual call. GCC reports a read through `get` at
// the read itself.
struct M { int x = 1; constexpr int get() const { return x; } };  //! error[gcc]
struct V { virtual constexpr int g() const { return 2; } };

extern const M m;
extern const M& ref;

static_assert(m.x == 1);       //! error
static_assert(m.get() == 1);   //! error
static_assert(ref.x == 1);     //! error

void parameters(const M& r, const V& rv) {
  static_assert(r.get() == 1);   //! error
  static_assert(rv.g() == 2);    //! error
}
