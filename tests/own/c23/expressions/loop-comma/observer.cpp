extern "C" {
unsigned long scalar_comma_for(unsigned long, unsigned long, unsigned long, unsigned long);
unsigned long scalar_comma_while(unsigned long, unsigned long, unsigned long, unsigned long);
}

#define scalar_comma_for cxx_scalar_comma_for
#define scalar_comma_while cxx_scalar_comma_while
#include "loops.h"
#undef scalar_comma_for
#undef scalar_comma_while

int main()
{
    if (scalar_comma_for(0, 2, 10, 99) != 13 || cxx_scalar_comma_for(0, 2, 10, 99) != 13)
        return 1;
    if (scalar_comma_for(1, 2, 10, 99) != 146 || cxx_scalar_comma_for(1, 2, 10, 99) != 146)
        return 2;
    if (scalar_comma_for(2, 2, 10, 99) != 1503 || cxx_scalar_comma_for(2, 2, 10, 99) != 1503)
        return 3;
    if (scalar_comma_while(0, 2, 10, 1) != 10 || cxx_scalar_comma_while(0, 2, 10, 1) != 10)
        return 4;
    if (scalar_comma_while(2, 2, 10, 1) != 14 || cxx_scalar_comma_while(2, 2, 10, 1) != 14)
        return 5;
    return 0;
}
