// N3220 6.7.3.4p1. A fresh alias does not allow changing the member type.
union Sample { int value; };
typedef union Sample { long value; } Reading; //! error:15
