// Member using-declarations naming a base's member types, data members and enumerators: a
// declaration named twice in one class scope ([namespace.udecl]/8), an inaccessible one (/14),
// one of a class that is not a base (/3), a name the base lacks, `typename` before a name that is
// no type ([temp.res.general]/4), and uses the using-declaration's own access forbids (/16).
// (#1425)
struct B {
  int u = 1;
  using X = int;
  enum { e = 2 };
  static int s;

private:
  int hidden;
  using Secret = int;
};
struct Twice : B {
  using B::u;
  using B::u;  //! error
  using B::X;
  using B::X;  //! error
  using B::e, B::e;  //! error
};
// Clang accepts the second declarator here and the third in D3 below (docs/compatibility.toml,
// member-using-repeated-declaration).
struct TypenameTwice : B {
  using B::X;
  using typename B::X;  //! error[ycxx]
  //! error[gcc]@-1
};
struct Private : B {
  using B::hidden;  //! error
  using typename B::Secret;  //! error
};
struct Other { int w; };
struct NotBase : B {
  using Other::w;  //! error
  using B::missing;  //! error
};
// Clang reports `'typename' keyword used on a non-type`; GCC accepts the declaration (see
// docs/compatibility.toml, member-using-typename-non-type).
struct NotAType : B {
  using typename B::u;  //! error[ycxx]
  //! error[clang]@-1
};
// [namespace.udecl]/8: `D1::i` and `D2::i` both name `C::i` (the draft's example).
struct C { int i; };
struct D1 : C {};
struct D2 : C {};
struct D3 : D1, D2 {
  using D1::i;
  using D1::i;  //! error
  using D2::i;  //! error[ycxx]
  //! error[gcc]@-1
};
// A public member made private by the using-declaration.
struct Narrowed : B {
private:
  using B::u;
  using B::e;
};
int f(Narrowed n) { return n.u; }  //! error
int g() { return Narrowed::e; }  //! error
template <class T> struct Dependent : T {
  using typename T::X;
  using typename T::X;  //! error
  using T::u;
  using T::u;  //! error
};
int main() { return 0; }
