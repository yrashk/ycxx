// EXIT: 42
// [dcl.fct] and [expr.call]. The GNU declaration and definition denote the same function.
int advance(int input) __attribute__((warn_unused_result));
int advance(int input) { return input + 1; }
int main() { return advance(41); }
