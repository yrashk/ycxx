#include <limits.h>

extern "C" {
typedef unsigned long Length;

int wrapper(unsigned char *out, Length *len, const unsigned char *in,
            Length count);
void expect_forwarding(unsigned char *out, Length *len, const unsigned char *in,
                       Length count);
}

int main(void)
{
    unsigned char output = 0;
    Length length = 41UL;
    const unsigned char input = 17;
    Length high_bit = ULONG_MAX ^ (ULONG_MAX >> 1);
    Length count = high_bit + 9UL;

    expect_forwarding(&output, &length, &input, count);

    if (wrapper(&output, &length, &input, count) != -23)
        return 1;
    if (output != 22)
        return 2;
    if (length != high_bit + 11UL)
        return 3;

    return 0;
}
