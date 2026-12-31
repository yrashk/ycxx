// N3096 6.5.2.5 and 6.7.10. Empty initialization gives a false boolean member.
// EXIT: 0
#include "api.h"
int main(void) {
    return (struct Meter){.tag = 17, .active = {}}.active;
}
