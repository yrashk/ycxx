// A data member, member type or enumerator a member using-declaration names conflicts with a
// member of the same name and with another using-declarator's declaration of the same name
// ([namespace.udecl]/10, [basic.scope.scope]/4). ycxx reports a data member's or enumerator's
// conflict at the using-declaration, GCC at the later declaration; Clang accepts the classes where
// the using-declaration comes first (docs/compatibility.toml, member-using-data-conflict). (#1425)
struct B {
  int u = 1;
  using X = int;
  enum { e = 2 };
  int f();
};
struct B2 {
  int u = 2;
  long f;
};
struct DataAfter : B {
  using B::u;  //! error[ycxx]
  int u;  //! error[gcc]
};
struct DataBefore : B {
  int u;
  using B::u;  //! error
};
struct TypeAfter : B {
  using B::X;
  int X;  //! error[ycxx]
  //! error[gcc]@-1
};
struct EnumeratorBefore : B {
  static const int e = 3;
  using B::e;  //! error
};
struct TwoBases : B, B2 {
  using B::u;
  using B2::u;  //! error
};
struct FunctionAndData : B, B2 {
  using B::f;
  using B2::f;  //! error
};
int main() { return 0; }
