// N3220 6.5.17.1. A const-qualified element is not modifiable.
void attempt(const bool *p) {
    p[1] = false; //! error
}
