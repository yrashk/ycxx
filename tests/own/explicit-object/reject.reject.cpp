// #312: where an explicit object parameter may be declared ([dcl.fct]/3, /6).
struct S {
  int a(int, this S);  //! error
  static int b(this S);  //! error
  virtual int c(this S);  //! error
  int d(this const S&) const;  //! error
  int e(this S&) &;  //! error
  S(this S);  //! error
  int g(this S&);
  int h(this S& self) { return this->h(); }  //! error
};
int i(this S);  //! error
int S::g(S&) { return 0; }  //! error
void j() { int (*p)(this S) = nullptr; }  //! error
