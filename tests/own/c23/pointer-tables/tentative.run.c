// N3096 6.9.2. A tentative array definition supplies null pointers.
static int *links[2];
extern int *links[];
static int cell = 13;

int main(void) {
    if (links[0] || links[1]) return 1;
    links[1] = &cell;
    return *links[1] != 13;
}
