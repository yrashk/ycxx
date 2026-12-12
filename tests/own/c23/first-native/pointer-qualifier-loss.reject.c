int drops_const(const int *source) {
    int *target = 0;
    target = source; //! error
    return target != 0;
}
