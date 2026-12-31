// N3096 6.5.3.1p1. Prefix decrement requires a writable element.
struct Input { const unsigned char *bytes; };
int bad(struct Input *p) {
    return --p->bytes[1]; //! error:12
}
