// N3096 6.7.2.1p4. unsigned int has 32 bits on AMD64 and AAPCS64.
struct State {
    unsigned int flags:33; //! error
};
