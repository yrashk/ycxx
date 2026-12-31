// N3096 6.2.1 and 6.7.2.2. A later declaration cannot supply this return expression.
long bad(void) {
    return Future; //! error:12
}
enum { Future = 7 };
