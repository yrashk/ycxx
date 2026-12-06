// CHECKS: sizeof-n bb-u a-v c-v value-v imported-unqualified e-v f-v sizeof-l s-width-1 s-width-2
#include "../coverage-checks.h"
// #1721 case 2: default template arguments that a later redeclaration adds are merged with the
// earlier declarations' ([temp.param]/12), so every lookup that reaches the template sees them:
// a qualified name, a `::`-qualified name, a name through an inline namespace, and a name a
// using-declaration brings in ([namespace.qual], [namespace.udecl]). The libycxx shape is
// `std::basic_string<C>` after forward declarations without defaults.
// EXIT: 0
namespace n {
template <class T, class U> struct B;
template <class T, class U = int> struct B { T t; U u; };
}  // namespace n

namespace source { template <class> struct Box { int v = 7; }; }
namespace imported { using source::Box; }
namespace source { template <class T = int> struct Box; }
namespace imported { int unqualified() { Box<> d; return d.v; } }
using source::Box;

namespace lib {
inline namespace v1 {
template <class T, class A> struct S;
template <class T, class A = long> struct S { A a; };
}  // namespace v1
}  // namespace lib

namespace s {
template <class C> struct traits {};
template <class C> struct alloc {};
template <class C, class T, class A> class basic_string;
template <class C, class T, class A> class basic_string;
template <class C, class T = traits<C>, class A = alloc<C>> class basic_string {
 public:
  C c{};
  int size() const { return sizeof(C); }
};
template <class C> int width(const s::basic_string<C>& v) { return v.size(); }
}  // namespace s

n::B<char>* b;
::n::B<char> bb{'a', 3};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("sizeof-n", (sizeof(n::B<char>::u) != sizeof(int)) ? true : false);
  checks.fail_if("bb-u", (bb.u != 3) ? true : false);
  source::Box<> a;
  checks.fail_if("a-v", (a.v != 7) ? true : false);
  imported::Box<> c;
  checks.fail_if("c-v", (c.v != 7) ? true : false);
  auto value = imported::Box<>{};
  checks.fail_if("value-v", (value.v != 7) ? true : false);
  checks.fail_if("imported-unqualified", (imported::unqualified() != 7) ? true : false);
  Box<> e;
  checks.fail_if("e-v", (e.v != 7) ? true : false);
  {
    using imported::Box;
    Box<> f;
    checks.fail_if("f-v", (f.v != 7) ? true : false);
  }
  lib::S<int> l{};
  checks.fail_if("sizeof-l", (sizeof(l.a) != sizeof(long)) ? true : false);
  s::basic_string<char> str;
  checks.fail_if("s-width-1", (s::width(str) != 1) ? true : false);
  checks.fail_if("s-width-2", (s::width(s::basic_string<short>{}) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
