// N3220 6.3.2.1 and 6.5.17.1. A const member prevents whole-object assignment.
struct Fixed { int value; const int id; };
int invalid(struct Fixed *a, const struct Fixed *b) {
    a[1] = b[0]; //! error:10
    return 0;
}
