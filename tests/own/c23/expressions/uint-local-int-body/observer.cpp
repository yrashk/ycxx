extern "C" {
int int_body_words(int);
int int_body_parameter(int);
int int_body_nonzero(int);
int int_body_high_bit(int);

#define int_body_words cxx_words
#define int_body_parameter cxx_parameter
#define int_body_nonzero cxx_nonzero
#define int_body_high_bit cxx_high_bit
#include "words.h"
#undef int_body_words
#undef int_body_parameter
#undef int_body_nonzero
#undef int_body_high_bit
}

int main()
{
    if (int_body_words(-4) != 7 || int_body_words(-3) != 1 || int_body_words(0) != 4)
        return 1;
    if (int_body_words(-2147483647 - 1) != 3 || int_body_words(2147483645) != 11 ||
        int_body_words(2147483647) != 2)
        return 2;
    if (int_body_parameter(0) != 7 || int_body_parameter(4) != 0 || int_body_parameter(-11) != 1)
        return 3;
    if (cxx_words(-4) != 7 || cxx_words(-3) != 1 || cxx_words(0) != 4 ||
        cxx_words(-2147483647 - 1) != 3 || cxx_words(2147483645) != 11 || cxx_words(2147483647) != 2)
        return 4;
    if (cxx_parameter(0) != 7 || cxx_parameter(4) != 0 || cxx_parameter(-11) != 1)
        return 5;
    if (int_body_nonzero(0) != 4 || int_body_nonzero(8) != 23 || int_body_nonzero(-1) != 23 ||
        cxx_nonzero(0) != 4 || cxx_nonzero(8) != 23 || cxx_nonzero(-1) != 23)
        return 6;
    if (int_body_high_bit(0) != 7 || int_body_high_bit(2147483647) != 7 ||
        int_body_high_bit(-2147483647 - 1) != 31 || int_body_high_bit(-1) != 31 ||
        cxx_high_bit(0) != 7 || cxx_high_bit(2147483647) != 7 ||
        cxx_high_bit(-2147483647 - 1) != 31 || cxx_high_bit(-1) != 31)
        return 7;
    return 0;
}
