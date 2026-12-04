// [expr.prim.lambda.capture]: a namespace-scope default cannot use a capture-default (#2210).
int f(int n = [=] { return 13; }()); //! error
