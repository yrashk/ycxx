// [dcl.typedef] and [expr.assign]. A const slot cannot be rebound.
typedef int *Pair[2];
void clear(const Pair items) {
    items[0] = nullptr; //! error
}
