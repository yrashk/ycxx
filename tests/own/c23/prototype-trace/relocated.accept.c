// N3220 6.2.1p4,7 and 6.7.7.4p6. The same names in a different translation unit
// bind to the parameter on the following prototype's second line.
#include "suffix.h"

int read_values(
    int count,
    const int values EXTENT);
int read_values(int, const int *);
