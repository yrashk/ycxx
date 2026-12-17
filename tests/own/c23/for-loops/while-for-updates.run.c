// N3220 6.8.6.2, 6.8.6.4, 6.5.3.5 and 6.5.4.1.
int main(void) {
    int rounds = 2;
    int total = 0;
    while (rounds > 0) {
        for (int i = 0; i < rounds; ++i) {
            int left = 2;
            while (left > 0) {
                total++;
                --left;
            }
            ++total;
        }
        rounds--;
    }
    if (total != 9)
        return 1;
    return 0;
}
