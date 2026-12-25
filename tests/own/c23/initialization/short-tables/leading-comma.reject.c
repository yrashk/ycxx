// N3220 §6.7.11p1. A list needs an initializer before the first comma.
static const unsigned short table[2] = {, 2}; //! error@2:41
