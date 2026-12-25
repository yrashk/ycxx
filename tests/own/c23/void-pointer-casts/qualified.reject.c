// N3096 6.5.16.1. The explicit cast preserves const on the pointed-to type.
int *expose(int *p) {
    return (const void *)p; //! error
}
