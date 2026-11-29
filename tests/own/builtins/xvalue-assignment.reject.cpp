// [expr.assign]/1: built-in assignment needs a modifiable lvalue; an xvalue is not one.
int i;
void f() {
  static_cast<int&&>(i) = 1; //! error
}
