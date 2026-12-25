// [dcl.link]. Read both C arrays and publish a response matrix.
extern "C" {
extern int grid[2][3];
extern const int mask[2][3];
int reply[2][3] = {};

int observe() {
    if (grid[0][2] || grid[1][1] != 6 || mask[1][2]) return -1;
    reply[1][0] = grid[0][1];
    grid[1][2] = 13;
    return reply[0][2] + grid[0][1] + mask[1][0];
}
}
