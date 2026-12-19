// N3220 §6.7.7.3p6. Both element types are supported but incompatible.
typedef unsigned char Byte;
static const Byte table[2] = {1};
static const unsigned short table[2]; //! error@4:29
