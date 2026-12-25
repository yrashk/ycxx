// [expr.unary.op]. A void expression cannot convert to bool.
struct Pending;
void observe(Pending *p);
int invalid(Pending *p) {
    return !observe(p); //! error
}
