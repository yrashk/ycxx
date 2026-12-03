// #312: a friend declaration declares no member function, so it has no explicit object parameter
// ([dcl.fct]/6, docs/compatibility.toml `explicit-object-friend`).
// XFAIL: gcc GCC 16 accepts an explicit object parameter in a friend function declaration.
struct S {
  friend int f(this S);  //! error
};
