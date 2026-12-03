// [class.base.init], [basic.life], [expr.const]: a member is initialized in declaration order,
// so a mem-initializer cannot read a member declared after it. A member without an initializer
// has no value to read either (#1870).
struct Later { int n; int a; constexpr Later(int k) : a(k), n(a) {} }; //! error[gcc]
constexpr int later() { Later l(4); return l.n; }
static_assert(later() == 4); //! error

struct Uninitialized { int a; int n; constexpr Uninitialized() { n = a; } }; //! error[gcc]
constexpr int uninitialized() { Uninitialized u; return u.n; }
static_assert(uninitialized() == 0); //! error

int main() {}
