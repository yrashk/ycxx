// N3220 §6.9.1p3. Even an all-zero list provides a definition.
static const unsigned short table[2];
static const unsigned short table[2] = {0};
static const unsigned short table[2];
static const unsigned short table[2] = {3}; //! error@5:29
