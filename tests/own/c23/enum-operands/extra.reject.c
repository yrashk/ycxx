// N3096 6.5.2.2. Each visible enumerator supplies one argument.
enum { Mode = -7, Next };
int observe(int);
int check(void) {
    return observe(Mode, Next);
}
//! error[ycxx]@5:26
//! error[gcc]@5:12
//! error[clang]@5:26
