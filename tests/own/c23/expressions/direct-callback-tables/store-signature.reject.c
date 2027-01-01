// N3096 6.5.16.1 and 6.7.6.3. The selected pointer requires a unary callback.
// FLAGS: -pedantic-errors
int first(int);
int wrong(int, int);
void bad(void) {
    int (*local[2])(int) = {first, first};
    local[0] = wrong;
}
//! error[ycxx]@7:16
//! error[gcc]@7:14
//! error[clang]@7:14
