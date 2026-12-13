// #1723: an explicit-specifier with a true condition keeps a conversion function out of
// copy-initialization ([over.match.copy]/1.2, [over.match.conv]/1.1), also when the condition
// depends on a class template's parameters or on the conversion function template's own
// ([temp.deduct.general]/5). The condition is a contextually converted constant expression of type
// bool, without narrowing ([dcl.fct.spec]/3, [expr.const]); the specifier appears once, inside the
// class definition ([dcl.fct.spec]/1).
template<class T> struct V { T t; };

struct A {
  explicit(true) operator int() const noexcept { return 1; }
  constexpr explicit(true) operator V<int>() const noexcept { return {3}; }
};

template<bool B> struct S {
  explicit(B) operator int() const { return 10; }
};

template<int Bytes> struct M {
  template<class U>
  constexpr explicit(sizeof(U) != Bytes) operator V<U>() const noexcept { return {U(1)}; }
  template<class U>
  explicit(sizeof(U) != Bytes) operator U() const noexcept { return U(1); }
};

A a;
int i = a; //! error
V<int> v = a; //! error
S<true> st;
int si = st; //! error
M<4> m;
V<long> ml = m; //! error
long mlong = m; //! error

struct Bad {
  explicit(2) operator int() const; //! error
  explicit(1.0) operator long() const; //! error
  explicit(true) explicit operator short() const; //! error
};
int f();
struct NotConstant { explicit(f()) operator int() const; }; //! error
explicit(true) int g(); //! error
