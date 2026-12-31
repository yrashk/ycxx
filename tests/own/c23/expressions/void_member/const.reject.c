// N3096 6.3.2.3 and 6.7.10p12. The initializer cannot discard pointee const.
struct Source { const void *data; };
void bad(struct Source *p) {
    unsigned char *selected = p->data;
}
//! error[ycxx]@4:31
//! error[gcc]@4:31
//! error[clang]@4:20
