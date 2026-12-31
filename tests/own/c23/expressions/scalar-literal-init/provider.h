#include "api.h"

int sequence(int n)
{
    int a = (int){n++}, b = {(struct Pair){.y = n++}.y};
    a = a + 3;
    return a * 100 + b * 10 + n;
}

int branch(int n)
{
    if (n) {
        unsigned char byte = {(int){n}};
        int saved = (struct Pair){n++, 5}.y;
        return byte + saved + n;
    }
    return n;
}

int omitted(int n)
{
    int result = 0;
    {
        int a = (int){}, b = (struct Pair){n++}.y;
        result = a + b + n;
    }
    return result;
}
