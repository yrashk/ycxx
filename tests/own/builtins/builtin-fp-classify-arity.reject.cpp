int classify(double x) {
    return __builtin_signbit(x, x); //! error
}
