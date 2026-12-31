// [expr.sizeof], [expr.sub] and [support.types.layout]. Use explicit array strides.
// PEER: observer.cpp
// EXIT: 0
#include "shelf.h"
extern "C" {
#include "api.h"

int label_offset(void) {
    return __builtin_offsetof(Shelf, labels) + 3 * sizeof(short);
}
int row_offset(void) {
    return __builtin_offsetof(Shelf, weights) + 3 * sizeof(int);
}
int weight_offset(void) {
    return __builtin_offsetof(Shelf, weights) + 5 * sizeof(int);
}
int grade_offset(void) {
    return __builtin_offsetof(Shelf, ticks) + 3 * sizeof(Tick) + __builtin_offsetof(Tick, grade);
}
}
