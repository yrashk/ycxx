// N3220 §6.7.11p1. Successive initializer expressions need a separator.
static const unsigned short table[2] = {1 2}; //! error@2:43
