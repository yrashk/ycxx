// N3096 6.5.2.3. The other table does not supply a missing member.
int lookup(void) {
    static struct { int key; const char *text; } a[] = {{4, "fog"}};
    static struct { int code; const char *text; } b[] = {{4, "dew"}};
    return b[0].key;
}
//! error[ycxx]@5:17
//! error[gcc]@5:16
//! error[clang]@5:17
