// N3220 6.3.2.1p1 and 6.5.17.1p2.
int replace(int input) {
    const unsigned char byte = input;
    byte = 0; //! error
    return byte;
}
