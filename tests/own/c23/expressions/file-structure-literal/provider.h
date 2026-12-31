#include "api.h"

struct Sample *left = &(struct Sample){7, -13, 19,};
Reading *right = &(Reading){7, -13, 19};
const struct Sample *view = &(Reading){.value = 23, .kind = 29, .value = 31};
Reading *empty = &(struct Sample){};
