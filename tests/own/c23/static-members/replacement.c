#include "entry.h"
extern struct Entry updated;

int main(void) {
    return updated.key != -3 || updated.flags != 4 || updated.stamp != 5 || updated.link != 0;
}
