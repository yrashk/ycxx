// N3096 6.2.1. The inner automatic object hides the external name locally.
int main(void) {
    extern int score;
    {
        int score = 3;
        score += 4;
        if (score != 7) return 1;
    }
    return score != 11;
}

int score = 11;
