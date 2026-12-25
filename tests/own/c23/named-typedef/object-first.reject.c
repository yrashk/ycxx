// N3096 and N3220 6.2.3p1. A typedef cannot take an existing object's ordinary name.
int Total;
typedef struct Count { int value; } Total; //! error:37
