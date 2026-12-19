// N3220 §§6.2.5p31, 6.7.1p5. The element qualification must agree.
static const unsigned short table[2];
static unsigned short table[2] = {1}; //! error@3:23
