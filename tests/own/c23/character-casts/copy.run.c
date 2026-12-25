// N3096 6.3.2.3 and 6.5. Copy every byte in address order, including the last.
typedef unsigned char Byte;
typedef const Byte *Reader;

static void copy(unsigned int *out, const unsigned int *in) {
    Byte *dest = (Byte *)out;
    Reader source = (Reader)in;
    for (unsigned int i = 0; i < sizeof *out; ++i) dest[i] = source[i];
}

int main(void) {
    const unsigned int source = 513;
    unsigned int dest = 17;
    copy(&dest, &source);
    return dest != 513;
}
