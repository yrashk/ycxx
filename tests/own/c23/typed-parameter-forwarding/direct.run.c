// N3096 6.3.2.1p2 and 6.5.2.2p2,6. Direct spellings retain pointer, wide and signed slots.
// PEER: observer.cpp
int process(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int);

int relay(unsigned char *out, unsigned long *length, const unsigned char *input,
          unsigned long count, int level) {
    return process(out, length, input, count, level);
}
