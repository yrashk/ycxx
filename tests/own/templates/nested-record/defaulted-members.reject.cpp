// #1187: a special member defaulted or deleted in a member class of a class template is deleted
// where its specialization's subobjects say so, or where it was deleted ([dcl.fct.def.default],
// [class.default.ctor], [class.copy.ctor], [class.copy.assign]); a use is ill-formed
// ([dcl.fct.def.delete]). GCC also locates the implicitly deleted definition, so each class
// template is on its use's line.
struct NoCopy { NoCopy(); NoCopy(const NoCopy&) = delete; NoCopy& operator=(const NoCopy&) = delete; };
template <class T> struct OA { struct A { A() = default; A(const A&) = default; T t; }; }; void copy_a(const OA<NoCopy>::A& a) { OA<NoCopy>::A b(a); } //! error
template <class T> struct OR { struct R { R() = default; T& r; }; }; void default_r() { OR<int>::R r; } //! error
template <class T> struct OM { struct M { M& operator=(M&&) = default; T t; }; }; void assign_m(OM<NoCopy>::M& a, OM<NoCopy>::M& b) { a = static_cast<OM<NoCopy>::M&&>(b); } //! error
template <class T> struct OD { struct D { D() = delete; explicit D(int) {} }; }; void default_d() { OD<int>::D d; } //! error
int main() { return 0; }
