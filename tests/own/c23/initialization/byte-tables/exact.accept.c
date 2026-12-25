// N3220 §§6.3.1.3p2, 6.7.11p12. With eight-bit bytes the values
// are 255, 0, 255, 17, 254 and 1 in that order.
static const unsigned char table[6] = {255, 256, -1, +17, -2U, 0x101ULL,};
