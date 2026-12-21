// N3096 6.2.4. The matrix persists across calls.
static int step(void) {
    typedef int Grid[3][2];
    static Grid state = {{1}, {}, {3, 4}};
    state[1][0] += state[2][1];
    return state[0][0] + state[1][0];
}

int main(void) {
    if (step() != 5) return 1;
    return step() != 9;
}
