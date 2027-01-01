// [expr.unary.op]. A scalar prvalue cannot supply the address.
int *bad = &int{17}; //! error
