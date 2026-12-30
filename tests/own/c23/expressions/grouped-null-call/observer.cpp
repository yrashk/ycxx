extern "C" {
#include "nullable.h"

int grouped_nulls(int);
int bare_nulls(int);
}

namespace {
int calls;
int last_label;

int cpp_control(int label)
{
    return inspect_nulls((nullptr), (nullptr), 0, nullptr, label);
}
}

extern "C" int inspect_nulls(Action action, const Marker *record, volatile unsigned char *byte, const void *context,
                             int label)
{
    ++calls;
    last_label = label;
    return !action && !record && !byte && !context ? 79 : 83;
}

int main()
{
    if (grouped_nulls(-37) != 79 || calls != 1 || last_label != -37)
        return 1;
    if (bare_nulls(41) != 79 || calls != 2 || last_label != 41)
        return 2;
    if (cpp_control(43) != 79 || calls != 3 || last_label != 43)
        return 3;
    return 0;
}
