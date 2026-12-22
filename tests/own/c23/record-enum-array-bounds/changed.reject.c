// N3220 6.7.3.4p1 and 6.7.7.3p6. The shorter array has the same padded record size.
#include "visible-enumerators.accept.c"
struct Buffer { Octet prefix; Octet data[33024]; unsigned short stamp; }; //! error:8
