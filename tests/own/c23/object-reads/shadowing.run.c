// N3096 6.2.1p4,7. Each inner declaration hides the file-scope object only in its scope.
int score = 17;

static int echo(int score) {
    return score;
}

int main(void) {
    if (echo(9) != 9)
        return 1;
    {
        int score = 3;
        if (score != 3)
            return 2;
    }
    if (score != 17)
        return 3;
    return 0;
}
