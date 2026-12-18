// N3220 §6.7.11p1. A comma cannot stand for an initializer.
static const unsigned short table[3] = {1,, 3}; //! error@2:43
