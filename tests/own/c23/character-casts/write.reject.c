// N3096 6.5.16. A cast to a pointer to const leaves the byte read-only.
void change(int *p) {
    const unsigned char *bytes = (const unsigned char *)p;
    bytes[0] = 0; //! error
}
