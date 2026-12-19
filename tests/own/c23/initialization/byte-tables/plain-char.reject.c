// N3220 §§6.2.5, 6.7.7.3p6. Plain char is distinct even if unsigned.
static const unsigned char table[2];
static const char table[2] = {7}; //! error@3:19
