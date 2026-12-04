// [expr.prim.lambda.capture]: a member default cannot use a capture-default (#2236).
struct Bad {
  int f(int n = [=] { return 13; }()); //! error
};
