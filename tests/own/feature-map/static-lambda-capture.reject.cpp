// [expr.prim.lambda.closure]: the static specifier requires an empty capture list.
int value() {
    int local = 1;
    return [local]() static { return 42; }(); //! error
}
