// N3220 6.5.3.3p2 and 6.5.17.2p1.
static void clear(unsigned *p) {
    p[0] = 0u;
}

int main(void) {
    int values[] = {3};
    clear(values); //! error
    return 0;
}
