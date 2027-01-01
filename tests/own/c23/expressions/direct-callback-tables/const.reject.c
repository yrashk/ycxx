// N3096 6.5.16. The elements are const pointers.
int second(int);
void bad(void) {
    int (*const local[2])(int) = {second, second};
    local[0] = second;
}
//! error[ycxx]@5:10
//! error[gcc]@5:14
//! error[clang]@5:14
