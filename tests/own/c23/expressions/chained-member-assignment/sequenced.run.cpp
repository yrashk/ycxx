// [expr.assign]
// EXIT: 0

#include "tally.h"

int main()
{
    Tally first = {9UL, 11U, 29};
    Tally selected = {17UL, 19U, 31};
    TallyRef destination = &first;
    // C++ evaluates the right operand before the destination address.
    destination->wide = (destination = &selected)->small = 1U;
    return destination != &selected || first.wide != 9UL || first.small != 11U || first.untouched != 29 ||
           selected.wide != 1UL || selected.small != 1U || selected.untouched != 31;
}
