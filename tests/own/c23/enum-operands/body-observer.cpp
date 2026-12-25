extern "C" {
int enum_body_early(int);
int enum_body_condition(int);
int enum_body_shadow(int);
int enum_body_loop(int);
int enum_body_file(void);
int enum_body_file_value = 29;

#define enum_body_early cxx_early
#define enum_body_condition cxx_condition
#define enum_body_shadow cxx_shadow
#define enum_body_loop cxx_loop
#define enum_body_file cxx_file
#include "values.h"
#undef enum_body_early
#undef enum_body_condition
#undef enum_body_shadow
#undef enum_body_loop
#undef enum_body_file
}

int main()
{
    if (enum_body_early(0) != -17 || enum_body_early(2) != 13 ||
        cxx_early(0) != -17 || cxx_early(2) != 13)
        return 1;
    if (enum_body_condition(6) != 7 || enum_body_condition(-1) != -17 ||
        cxx_condition(6) != 7 || cxx_condition(-1) != -17)
        return 2;
    if (enum_body_shadow(0) != -17 || enum_body_shadow(1) != 8 || enum_body_shadow(-6) != 1 ||
        cxx_shadow(0) != -17 || cxx_shadow(1) != 8 || cxx_shadow(-6) != 1)
        return 3;
    if (enum_body_loop(6) != 0 || enum_body_loop(7) != 7 ||
        cxx_loop(6) != 0 || cxx_loop(7) != 7)
        return 4;
    if (enum_body_file() != 36 || cxx_file() != 36)
        return 5;
    enum_body_file_value = -19;
    if (enum_body_file() != -12 || cxx_file() != -12)
        return 6;
    return 0;
}
