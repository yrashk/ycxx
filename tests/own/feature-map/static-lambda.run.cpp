// [expr.prim.lambda.closure]: a lambda with a static call operator also converts to a function pointer.
int main() {
    auto twice = [](int value) static { return 2 * value; };
    int (*function)(int) = twice;
    return twice(21) == 42 && function(21) == 42 ? 0 : 1;
}
