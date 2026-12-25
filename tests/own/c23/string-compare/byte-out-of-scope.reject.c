// N3220 6.2.1p4 and 6.5.2p2.
int inspect(int input) {
    if (input) {
        unsigned char byte = input;
        return byte;
    }
    return byte; //! error
}
