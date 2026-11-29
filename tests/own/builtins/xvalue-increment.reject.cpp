// [expr.pre.incr]/1: the operand is a modifiable lvalue; an xvalue is not one.
int i;
void f() {
  ++static_cast<int&&>(i); //! error
}
