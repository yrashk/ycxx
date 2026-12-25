// N3096 6.2.1p7, 6.2.2p2 and 6.3.2.1p2.
// PEER: provider.cpp
extern int sample;

int read_sample(void) {
    return sample;
}

int has_sample(void) {
    if (sample)
        return 1;
    return 0;
}
