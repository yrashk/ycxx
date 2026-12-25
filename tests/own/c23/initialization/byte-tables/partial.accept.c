// N3220 §6.7.11p11,20. A single explicit byte and fourteen default zeros.
typedef unsigned char Byte;
typedef Byte Unit;
static const Unit table[15] = {0x80U,};
