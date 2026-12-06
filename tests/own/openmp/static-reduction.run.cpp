// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

int checked_sum(int bound) {
    int total = 11;
    int visits[7] = {};
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        int contribution = i + 1;
        visits[i] = contribution;
        total += contribution;
    }
    for (int i = 0; i < 7; ++i) {
        int expected = i < bound ? i + 1 : 0;
        if (visits[i] != expected)
            return -1;
    }
    return total;
}

int main() {
    if (checked_sum(7) != 39)
        return 1;
    if (checked_sum(0) != 11)
        return 2;
    if (checked_sum(-3) != 11)
        return 3;
    return 0;
}
