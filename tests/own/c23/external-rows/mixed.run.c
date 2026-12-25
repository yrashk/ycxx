// PEER: observer.cpp
// N3096 6.2.2. Both units observe the same rows and their mutations.
int grid[2][3] = {{4}, {5, 6, 7}};
const int mask[2][3] = {{1, 2}, {3}};
extern int reply[2][3];
int observe(void);

int main(void) {
    grid[0][1] = 8;
    if (observe() != 11) return 1;
    if (grid[1][2] != 13 || reply[1][0] != 8) return 2;
    reply[0][2] = 6;
    return observe() != 17;
}
