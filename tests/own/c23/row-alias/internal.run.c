// N3096 6.2.2. The block declaration retains the pointer's internal linkage.
typedef int (*View)[2];
static int grid[2][2] = {{1, 2}, {3, 4}};
static View cursor = grid;

static void advance(void) {
    extern int (*cursor)[2];
    cursor = cursor + 1;
    (*cursor)[1] = 9;
}

int main(void) {
    advance();
    return cursor[0][0] != 3 || grid[1][1] != 9;
}
