// [expr.assign]. Const qualifies the aliased pointer.
typedef int (*View)[2];
void advance(const View p) {
    p = p + 1; //! error
}
