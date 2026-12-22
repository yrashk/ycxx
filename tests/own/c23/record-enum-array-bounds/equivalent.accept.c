// N3220 6.7.3.4p1 and 6.7.7.3p6. The enum expression and literal denote equal bounds.
#include "visible-enumerators.accept.c"
struct Buffer { Octet prefix; Octet data[33025]; unsigned short stamp; };
