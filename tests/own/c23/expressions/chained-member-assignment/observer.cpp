#include "tally.h"

int main()
{
    Tally c = {4294967305UL, 7, 23};
    return reset_tally(&c) != 73 || c.wide != 1UL || c.small != 1U || c.untouched != 23;
}
