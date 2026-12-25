extern "C" int keep_reading(int);

#define keep_reading cxx_keep_reading
#include "locals.h"
#undef keep_reading

int main()
{
    if (keep_reading(-17) != -17 || cxx_keep_reading(-17) != -17)
        return 1;
    if (keep_reading(0) != 0 || cxx_keep_reading(0) != 0)
        return 2;
    if (keep_reading(43) != 43 || cxx_keep_reading(43) != 43)
        return 3;
    return 0;
}
