// N3096 6.2.1. Resolve the nearest visible static before and after the inner block.
static int cell = 2;

int main(void) {
    static int *file = &cell;
    static int cell = 3;
    {
        static int *outer = &cell;
        static int cell = 5;
        static int *inner = &cell;
        if (*file != 2 || *outer != 3 || *inner != 5) return 1;
        *inner = 7;
        *outer = 11;
        if (cell != 7) return 2;
    }
    static int *again = &cell;
    return *again != 11 || *file != 2;
}
