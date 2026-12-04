// [dcl.constexpr], [expr.const.core]: initialize the local by assignment before reading it.
constexpr int evaluate() {
    int result;
    result = 42;
    return result;
}
static_assert(evaluate() == 42);
