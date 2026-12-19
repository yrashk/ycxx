// N3220 §6.9.1p3. A second initializer violates the single-definition rule.
static const unsigned char table[1] = {0};
static const unsigned char table[1];
static const unsigned char table[1] = {0}; //! error@4:28
