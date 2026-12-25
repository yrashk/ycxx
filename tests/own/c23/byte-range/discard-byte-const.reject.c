// N3220 6.3.2.1, 6.5.3.3p2 and 6.5.17.2p1.
static int first(unsigned char *p) {
    return p[0];
}

int main(void) {
    const unsigned char bytes[] = {255};
    return first(bytes); //! error
}
