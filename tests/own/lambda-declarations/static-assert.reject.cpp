// [expr.prim.lambda.capture]/3: this assertion's scope does not permit a capture-default.
static_assert([=] { return true; }()); //! error

// [dcl.pre]: the assertion reports a false result after evaluating the closure.
static_assert([] { return false; }()); //! error
