// N3096 6.5.2.5 and 6.7.10. A trailing comma leaves the last member implicit.
// EXIT: 0
#include "api.h"

int main(void) {
    return (struct Point){17, -23,}.z;
}
