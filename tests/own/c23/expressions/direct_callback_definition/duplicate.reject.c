// N3220 6.7.1 and 6.7.7.4. Both names belong to the outer parameter list.
int apply(int value, int (*value)(int)) { //! error:28
    return 0;
}
