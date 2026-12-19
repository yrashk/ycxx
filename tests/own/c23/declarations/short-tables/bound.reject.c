// N3220 §§6.7.1p5, 6.7.7.3p6. The two constant bounds must agree.
static const unsigned short table[12];
static const unsigned short table[13]; //! error@3:29
