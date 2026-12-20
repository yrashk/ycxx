// PEER: provider.cpp
// N3096 6.2.2 and 6.6. The element is in a separately defined array.
extern int supplied[3];
int *published = supplied + 2;
int observe(void);

int main(void) {
    if (*published != 31 || published != &supplied[2]) return 1;
    *published = 43;
    return observe() != 43;
}
