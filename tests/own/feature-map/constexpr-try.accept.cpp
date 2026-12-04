// [dcl.constexpr], [expr.const.core]: evaluating a try block without throwing is permitted.
// XFAIL: ycxx the constant evaluator cannot execute the try block yet (#102)
constexpr int evaluate() {
    try {
        return 42;
    } catch (...) {
        return 0;
    }
}
static_assert(evaluate() == 42);
