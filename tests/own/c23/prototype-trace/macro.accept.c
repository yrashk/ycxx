// N3220 6.2.1p4,7. Each expansion refers to the count in its own prototype.
#include "suffix.h"
int read_values(int count, const int values EXTENT);
int read_values(int, const int *);
int copy_values(int count, int values EXTENT);
int copy_values(int, int *);
