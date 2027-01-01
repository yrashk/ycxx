// N3096 6.5.3.4p1. The expression designates a type completed only after this use.
struct Pending;
unsigned long bad(struct Pending *p) {
    return sizeof(*p);
}
struct Pending { int code; };
//! error@4:18
