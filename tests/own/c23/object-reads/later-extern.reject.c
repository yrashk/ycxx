// N3096 6.2.1p7 and 6.5.1p2.
int has_sample(void) {
    if (sample) //! error
        return 1;
    return 0;
}

extern int sample;
