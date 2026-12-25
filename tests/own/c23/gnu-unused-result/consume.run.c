// EXIT: 42
// N3220 4p6 and 6.5.3.3. The caller consumes the result of the annotated function.
int advance(int input) __attribute__((warn_unused_result));
int advance(int input) { return input + 1; }
int main(void) { return advance(41); }
