// N3220 §§6.7.1p5, 6.7.7.3p6. Initialization cannot change the earlier bound.
static const unsigned short table[3];
static const unsigned short table[4] = {3}; //! error@3:29
