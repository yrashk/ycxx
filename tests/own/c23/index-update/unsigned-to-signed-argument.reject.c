// N3220 6.5.3.3p2 and 6.5.17.2p1.
static void clear(int *p) {
    p[0] = 0;
}

int main(void) {
    unsigned values[] = {3u};
    clear(values); //! error
    return 0;
}
