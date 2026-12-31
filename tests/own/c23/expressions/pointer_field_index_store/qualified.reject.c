// N3096 6.5.16p2. A writable pointer can designate a read-only byte.
struct Input { const unsigned char *bytes; };
void bad(struct Input *p) {
    p->bytes[0] += 1; //! error:17
}
