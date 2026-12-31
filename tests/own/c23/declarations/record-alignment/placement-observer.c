// Check linked addresses from declarations that give the observer no extra alignment.
#include <stdint.h>

struct Sample { int code; int count; };
extern struct Sample ordinary;
extern struct Sample small;
extern struct Sample middle;
extern struct Sample large;

int main(void)
{
    if ((uintptr_t)&ordinary % 4 || ordinary.code != 13 || ordinary.count != 29)
        return 1;
    if ((uintptr_t)&small % 8 || small.code != 31 || small.count != 47)
        return 2;
    if ((uintptr_t)&middle % 16 || middle.code != 53 || middle.count != 61)
        return 3;
    if ((uintptr_t)&large % 32 || large.code != 73 || large.count != 89)
        return 4;
    return 0;
}
