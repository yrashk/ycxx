// PEER: provider.cpp
// N3096 6.2.2 and 6.6. The extern declaration suffices to form the address constant.
extern int supplied;
int *published = {&supplied,};
static const int *reader = &supplied;
int observe(void);

int main(void) {
    if (published != &supplied || *reader != 13) return 1;
    *published = 29;
    if (observe() != 29) return 2;
    return *reader != 31;
}
