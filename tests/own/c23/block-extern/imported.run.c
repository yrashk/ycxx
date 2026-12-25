// PEER: provider.cpp
// N3096 6.2.2. The declarations refer to objects supplied by another unit.
extern int counter;
extern int *published;
int observe(void);
static int hidden = 7;

int main(void) {
    extern int counter, *published, hidden;
    static int *saved = &counter;
    if (counter != 13 || saved != published || hidden != 7) return 1;
    hidden = 19;
    *saved = 23;
    if (observe() != 23) return 2;
    return counter != 31 || hidden != 19;
}
