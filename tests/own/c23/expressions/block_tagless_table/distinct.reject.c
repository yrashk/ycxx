// N3096 6.7.2.3 and 6.5.16.1. Tagless definitions declare distinct types.
void copy(void) {
    static struct { int code; const char *text; } a[] = {{3, "sky"}};
    static struct { int code; const char *text; } b[] = {{4, "sea"}};
    a[0] = b[0];
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:10
