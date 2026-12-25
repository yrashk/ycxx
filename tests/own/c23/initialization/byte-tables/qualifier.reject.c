// N3220 §§6.2.5p31, 6.7.1p5. The definition loses element qualification.
static const unsigned char table[2];
static unsigned char table[2] = {7}; //! error@3:22
