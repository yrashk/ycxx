// N3096 and N3220 6.2.3p1. An object cannot take an existing typedef's ordinary name.
typedef struct Count { int value; } Total;
int Total; //! error:5
