// N3096 §6.5.8p2. The void pointer exception for equality does not extend to order.
int invalid(void *p, int *q) {
    return p < q; //! error@3:14
}
