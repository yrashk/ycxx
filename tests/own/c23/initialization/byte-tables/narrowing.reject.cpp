// [dcl.init.list] On eight-bit-byte targets, 256 fits unsigned short only.
static const unsigned short wide[1] = {256};
static const unsigned char narrow[1] = {256}; //! error@3:41
