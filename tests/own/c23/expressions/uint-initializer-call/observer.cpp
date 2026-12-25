extern "C" {
int inspect_word(int, int, int);
unsigned long widen_word(void);

#define inspect_word cxx_inspect_word
#define widen_word cxx_widen_word
#include "words.h"
#undef inspect_word
#undef widen_word
}

static int seen_first;
static int seen_second;
static int seen_mode;
static int calls;

extern "C" unsigned int word_provider(int first, int second, int mode)
{
    seen_first = first;
    seen_second = second;
    seen_mode = mode;
    ++calls;
    return mode ? 0x80000123U : 0x123U;
}

int main()
{
    if (inspect_word(-7, 41, 13) != 23 || calls != 1 || seen_first != 41 || seen_second != -7 || seen_mode != 13)
        return 1;
    if (inspect_word(61, -17, 0) != 3 || calls != 2 || seen_first != -17 || seen_second != 61 || seen_mode != 0)
        return 2;
    if (cxx_inspect_word(2, 17, 7) != 23 || calls != 3 || seen_first != 17 || seen_second != 2 || seen_mode != 7)
        return 3;
    if (widen_word() != 0x80000161UL || calls != 4 || seen_first != 5 || seen_second != 11 || seen_mode != 9)
        return 4;
    if (cxx_widen_word() != 0x80000161UL || calls != 5 || seen_first != 5 || seen_second != 11 || seen_mode != 9)
        return 5;
    return 0;
}
