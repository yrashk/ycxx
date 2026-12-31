#include "shelf.h"
extern "C" {
#include "api.h"
}

int main() {
    if (label_offset() != __builtin_offsetof(Shelf, labels[3]))
        return 1;
    if (row_offset() != __builtin_offsetof(Shelf, weights[1]))
        return 2;
    if (weight_offset() != __builtin_offsetof(Shelf, weights[1][2]))
        return 3;
    if (grade_offset() != __builtin_offsetof(Shelf, ticks[3].grade))
        return 4;
    return 0;
}
