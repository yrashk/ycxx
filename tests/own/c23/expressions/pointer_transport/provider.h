#include "api.h"

struct Cell copy_cell(struct Cell cell) {
    return cell;
}

struct Task copy_task(struct Task task) {
    return task;
}

int forward(struct Cell cell, struct Task task) {
    return observe(cell, task);
}

union U copy_union(union U value) {
    return value;
}
