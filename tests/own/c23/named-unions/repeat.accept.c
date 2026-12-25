// N3220 6.2.7p1 and 6.7.3.4p1. Both declarations specify the same ordered member types.
union Sample { unsigned int value; char label[4]; };
typedef union Sample { unsigned value; char label[4]; } Reading;
