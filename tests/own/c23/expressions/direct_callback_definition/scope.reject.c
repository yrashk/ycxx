// N3220 6.2.1. The callback's parameter has prototype scope.
int apply(int (*fn)(int inner), int value) {
    return inner; //! error:12
}
