// N3096 6.7.10. Initialization cannot silently remove the cast's qualifier.
void check(const int *p) {
    signed char *bytes = (const signed char *)p; //! error
}
