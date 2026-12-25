// N3096 6.3.1.3p2 and 6.7.2.2p3. The cast computes a representable value before the check.
enum Band : unsigned char {
    low = (unsigned char)-1
};
