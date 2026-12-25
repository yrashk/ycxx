// N3096 6.2.1. A bound sees the typedef until the declarator is complete.
int main(void) {
    typedef char Width;
    int pair[2] = {2, 5};
    {
        int (*Width)[sizeof(Width) + 1] = &pair;
        if ((*Width)[1] != 5 || sizeof *Width != sizeof pair) return 1;
    }
    return sizeof(Width) != 1;
}
