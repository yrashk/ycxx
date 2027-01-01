#include "api.h"

int *left = &(static int){13};
int *right = &(static int){13};
struct Point *east = &(static struct Point){.y = 23};
struct Point *west = &(static struct Point){0, 23};
