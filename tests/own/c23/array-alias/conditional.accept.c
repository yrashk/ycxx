// N3096 6.5.3.4, 6.6 and 6.7.6.2. Native targets have 16-bit short.
typedef unsigned short Half;
typedef Half Unit;
typedef unsigned char Octets[sizeof(Unit) == 2 ? 4 : -1];
typedef Unit Pairs[sizeof(Half) != 2 ? -1 : 2];
typedef Unit Safe[sizeof(Unit) == 2 ? 3 : 1 / 0];
