// N3096 6.5.2.1, 6.6 and 7.21. The index selects the stride of the current element.
// PEER: observer.cpp
// EXIT: 0
#include "shelf.h"
#include "api.h"

enum { Selected = 2 };
enum { Label = __builtin_offsetof(Rack, labels[1 + 2]) };
enum { Row = __builtin_offsetof(struct Shelf, weights[1]) };
enum { Weight = __builtin_offsetof(Rack, weights[1][Selected]) };
enum { Grade = __builtin_offsetof(struct Shelf, ticks[Selected + 1].grade) };

int label_offset(void) { return Label; }
int row_offset(void) { return Row; }
int weight_offset(void) { return Weight; }
int grade_offset(void) { return Grade; }
