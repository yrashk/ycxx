// N3096 6.7.6.2p1. The literal control uses the same element count as the sum.
typedef unsigned char Octet;
struct Buffer { Octet prefix; Octet data[33025]; unsigned short stamp; };
