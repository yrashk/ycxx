// N3220 6.7.1p4 and 6.7.7.4p6,14. Array adjustment preserves the element type.
typedef int (*Scan)(const int data[4], int length);
typedef int (*Scan)(const int *, int);
