// N3096 6.5.4. The explicitly unqualified view refers to a writable object.
int main(void) {
    unsigned short value = 13;
    const unsigned short *view = &value;
    char *bytes = (char *)view;
    for (unsigned int i = 0; i < sizeof value; ++i) bytes[i] = 0;
    return value != 0;
}
