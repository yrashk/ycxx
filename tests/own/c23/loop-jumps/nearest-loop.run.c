// N3220 6.2.1, 6.8.6.2-4 and 6.8.7.3-4.
int main(void) {
    int total = 0;
    for (int i = 1; i < 4; ++i) {
        int j = 0;
        while (j < 5) {
            ++j;
            {
                int i = j;
                if (i == 2)
                    continue;
                if (i == 4)
                    break;
                total += i;
            }
        }
        if (j != 4)
            return 1;
        total += i;
    }
    // Each inner loop adds 1 + 3. The outer loop adds 1 + 2 + 3.
    if (total != 18)
        return 2;
    return 0;
}
