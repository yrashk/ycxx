#include "api.h"

static int local_step(int n);

Action active = adjust;
Action addressed = &adjust;
Action hidden = local_step;
Action same_hidden = &local_step;
Action pending;
Action zero = 0;
Action empty = nullptr;

static int local_step(int n)
{
    return n - 31;
}
