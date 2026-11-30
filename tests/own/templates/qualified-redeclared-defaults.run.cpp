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

int main() {
  if (sizeof(n::B<char>::u) != sizeof(int)) return 1;
  if (bb.u != 3) return 2;
  source::Box<> a;
  if (a.v != 7) return 3;
  imported::Box<> c;
  if (c.v != 7) return 4;
  auto value = imported::Box<>{};
  if (value.v != 7) return 5;
  if (imported::unqualified() != 7) return 9;
  Box<> e;
  if (e.v != 7) return 10;
  {
    using imported::Box;
    Box<> f;
    if (f.v != 7) return 11;
  }
  lib::S<int> l{};
  if (sizeof(l.a) != sizeof(long)) return 6;
  s::basic_string<char> str;
  if (s::width(str) != 1) return 7;
  if (s::width(s::basic_string<short>{}) != 2) return 8;
  return 0;
}
