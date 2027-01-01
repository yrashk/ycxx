extern "C" {
#include "api.h"
}

int main()
{
    Samples values = {37, {}};
    fill(&values);
    if (values.tag != 37) return 1;
    const unsigned long long expected[] = {
        0x4010cccccccccccdULL, 0x4045000000000000ULL, 0x4020000000000000ULL,
        0x4014000000000000ULL, 0x3ff0000000000001ULL, 0x7fefffffffffffffULL
    };
    for (int i = 0; i < 6; ++i)
        if (__builtin_bit_cast(unsigned long long, values.d[i]) != expected[i])
            return i + 2;
    return 0;
}
