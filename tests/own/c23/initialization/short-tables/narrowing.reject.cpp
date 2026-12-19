// [dcl.init.list] Negative one is not representable by unsigned short.
static const unsigned short table[2] = {1, -1}; //! error@2:44
