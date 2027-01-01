// N3096 6.2.7 and 6.5.2.2. The factory returns a unary pointer defined using a typedef elsewhere.
#include "api.h"

int apply(int n)
{
    int result = pick()(n++);
    return result + n;
}

int main(void)
{
    return apply(7) != 22;
}
