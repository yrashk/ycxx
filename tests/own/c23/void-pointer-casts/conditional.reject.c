// N3096 6.5.15. The conditional result points to const void, so it cannot be indexed.
int first(int *p) {
    return (p ? p : (const void *)0)[0]; //! error
}
