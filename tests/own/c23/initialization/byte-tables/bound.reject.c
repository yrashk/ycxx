// N3220 §§6.7.1p5, 6.7.7.3p6. The bound must agree with the earlier definition.
static const unsigned char table[15] = {1};
static const unsigned char table[16]; //! error@3:28
