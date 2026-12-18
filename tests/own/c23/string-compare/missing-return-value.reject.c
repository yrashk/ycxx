// N3220 6.8.7.5p1.
int inspect(const char *text) {
    for (;;) {
        unsigned char byte = text[0];
        if (byte == 0)
            return; //! error
        return byte;
    }
}
