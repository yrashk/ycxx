// #2129 [dcl.init.ref]/5.4.4: an rvalue reference binds to no lvalue of a reference-related type:
// the same type, a similar one ([conv.qual]) or a derived class, even through an ambiguous base.
struct S { S(const char*); };
struct B {};
struct D : B {};
struct X : B {};
struct Y : B {};
struct Z : X, Y {};
int take(S&&);
int take_int(int&&);
void reject(int i, const int ci, int* p, S s, const S cs, D d, Z z) {
  int&& same = i; //! error
  int&& from_const = ci; //! error
  const int*&& similar = p; //! error
  S&& object = s; //! error
  const S&& from_const_object = cs; //! error
  B&& base = d; //! error
  B&& ambiguous = z; //! error
  take(s); //! error
  take_int(i); //! error
}
