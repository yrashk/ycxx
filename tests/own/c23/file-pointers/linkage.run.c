// PEER: owner.cpp
// N3096 6.2.2. The first extern inherits internal linkage, the second imports a pointer.
static int *slot;
extern int *slot;
extern int *imported;
int *published;
int *observe(void);
static int value;

int main(void) {
    if (slot || published || imported == nullptr) return 1;
    if (*imported != 17) return 2;
    slot = &value;
    *slot = 23;
    published = imported;
    *published = 31;
    if (observe() != imported || *imported != 31) return 3;
    return *slot != 23 || slot == imported;
}
