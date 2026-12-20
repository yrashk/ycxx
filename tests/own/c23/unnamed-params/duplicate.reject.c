// N3096 6.7p3 and 6.9.1p9. An unnamed parameter does not split the scope.
int inspect(int n, int *, int n) { //! error:31
    return 0;
}
