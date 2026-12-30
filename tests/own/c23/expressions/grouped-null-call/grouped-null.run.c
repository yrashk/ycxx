// N3096 6.3.2.3, 6.5.2.2 and 6.5.16.1, null pointer conversion in prototype calls.
// PEER: observer.cpp
// EXIT: 0

#include "nullable.h"

int grouped_nulls(int label)
{
    return inspect_nulls(CALL_NULL, CALL_NULL, ((0b0'0UL)), (nullptr), label);
}

int bare_nulls(int label)
{
    return inspect_nulls(0, nullptr, 0x0UL, nullptr, label);
}
