// N3096 6.5.3.2 and 6.5.16p2. Indirection yields a const integer.
struct Reader { const int *cursor; };
void bad(struct Reader *p, int x) {
    *p->cursor++ = x;
}
//! error[ycxx]@4:18
//! error[gcc]@4:18
//! error[clang]@4:18
