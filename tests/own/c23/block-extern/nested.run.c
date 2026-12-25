// N3096 6.2.1. An inner automatic object temporarily hides a block extern declaration.
static int score = 7;

static int change(void) {
    extern int score;
    int *outside = &score;
    {
        int score = 13;
        ++score;
        if (score != 14 || *outside != 7) return 1;
    }
    {
        extern int score;
        score += 4;
    }
    return &score != outside || score != 11;
}

int main(void) {
    if (change()) return 1;
    return score != 11;
}
