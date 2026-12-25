// N3220 6.2.7p1 and 6.7.3.4p1. Splitting the lists preserves the ordered members.
#include "records.h"
struct Pair { int left; int right; };
struct Policy { Count flags; Count probes[2]; char tag; };
struct List { const int left[2]; const int middle; const int right[3]; int end; };
