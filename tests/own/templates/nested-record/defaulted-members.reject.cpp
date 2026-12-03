// #1187: a special member defaulted or deleted in a member class of a class template is deleted
// where its specialization's subobjects say so, or where it was deleted ([dcl.fct.def.default],
// [class.default.ctor], [class.copy.ctor], [class.copy.assign]); a use is ill-formed
// ([dcl.fct.def.delete]).
struct NoCopy { NoCopy(); NoCopy(const NoCopy&) = delete; NoCopy& operator=(const NoCopy&) = delete; };
template <class T> struct O {
  struct A { A() = default; A(const A&) = default; T t; };
  struct R { R() = default; T& r; };
  struct M { M& operator=(M&&) = default; T t; };
  struct D { D() = delete; explicit D(int) {} };
};
void copy_a(const O<NoCopy>::A& a) { O<NoCopy>::A b(a); } //! error
void default_r() { O<int>::R r; } //! error
void assign_m(O<NoCopy>::M& a, O<NoCopy>::M& b) { a = static_cast<O<NoCopy>::M&&>(b); } //! error
void default_d() { O<int>::D d; } //! error
int main() { return 0; }
