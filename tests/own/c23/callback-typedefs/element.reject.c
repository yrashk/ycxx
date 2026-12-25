// N3220 6.7.1p4 and 6.7.7.4p6,14. Adjustment leaves the pointed-to int qualified.
typedef int (*Scan)(const int data[4], int length);
typedef int (*Scan)(int *, int); //! error:15
