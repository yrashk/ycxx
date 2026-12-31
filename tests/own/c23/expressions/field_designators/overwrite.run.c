// N3096 6.7.10. The last clause for the designated member supplies its value.
// EXIT: 37
#include "api.h"
int main(void) {
    return (struct Range){.high = -8, .high = 37}.high;
}
