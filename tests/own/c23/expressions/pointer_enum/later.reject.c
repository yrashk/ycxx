// N3096 6.2.1 and 6.5.15. The limit has not been declared at this point.
void bad(unsigned long size, int *a, int *b) {
    int *selected = size <= Later ? a : b; //! error:29
}
enum { Later = 5 };
