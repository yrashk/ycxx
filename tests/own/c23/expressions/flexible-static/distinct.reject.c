// N3096 6.2.7. The declaration and definition must have compatible types.
#include "report.h"
struct Other { int id; int count; int data[]; };
extern struct Report entry;
struct Other entry = {17, 29};
//! error@5:14
