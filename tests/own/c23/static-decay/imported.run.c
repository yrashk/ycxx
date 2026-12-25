// PEER: provider.cpp
// N3096 6.2.2 and 6.6. The definition of the external array lives in another unit.
extern int numbers[];
int *published = numbers;
int observe(void);

int main(void) {
    if (published != numbers || *published != 11) return 1;
    *published = 23;
    if (observe() != 23) return 2;
    return *published != 31;
}
