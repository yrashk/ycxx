// N3220 6.5.3.3 and 6.7.7.4. The callback requires one argument.
int apply(int (*fn)(int), int value) {
    return fn();
}
//! error[ycxx]@3:15
//! error[gcc]@3:12
//! error[clang]@3:15
