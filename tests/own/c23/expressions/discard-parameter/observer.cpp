extern "C" {
void discard_then_record(void *, void *, unsigned long, unsigned long);
unsigned long discard_then_return(const void *, unsigned long, unsigned long);
unsigned long discard_then_forward_value(unsigned long);
int discard_then_forward_status(unsigned long);

#define discard_then_record cxx_discard_then_record
#define discard_then_return cxx_discard_then_return
#define discard_then_forward_value cxx_discard_then_forward_value
#define discard_then_forward_status cxx_discard_then_forward_status
#include "discard.h"
#undef discard_then_record
#undef discard_then_return
#undef discard_then_forward_value
#undef discard_then_forward_status
}

static const void *addresses[4];
static unsigned long counts[4];
static unsigned used;

extern "C" void record_discarded_parameters(const void *address, unsigned long count)
{
    if (used < 4) {
        addresses[used] = address;
        counts[used] = count;
    }
    ++used;
}

extern "C" unsigned long downstream_value(unsigned long value)
{
    return value ^ 0x200000000UL;
}

extern "C" int downstream_status(unsigned long value)
{
    return value == 0x40000000BUL ? -13 : 1;
}

int main()
{
    int left = 17;
    int right = 41;
    discard_then_record(&left, &right, 19UL, 37UL);
    cxx_discard_then_record(&right, &left, 61UL, 89UL);
    if (used != 4)
        return 1;
    if (addresses[0] != &right || addresses[1] != &left || counts[0] != 19UL || counts[1] != 37UL)
        return 2;
    if (addresses[2] != &left || addresses[3] != &right || counts[2] != 61UL || counts[3] != 89UL)
        return 3;
    if (discard_then_return(&left, 13UL, 0x100000007UL) != 0x100000007UL ||
        cxx_discard_then_return(&right, 23UL, 0x100000009UL) != 0x100000009UL)
        return 4;
    if (discard_then_forward_value(0x10000000DUL) != 0x30000000DUL ||
        cxx_discard_then_forward_value(0x10000000FUL) != 0x30000000FUL)
        return 5;
    if (discard_then_forward_status(0x40000000BUL) != -13 || cxx_discard_then_forward_status(0x40000000BUL) != -13)
        return 6;
    return 0;
}
