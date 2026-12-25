// N3096 6.6 and 6.7.10. Each expression contributes one element.
int values[] = {2 * 3, 1 + 2, (9 - 13) * 5, 17 % 5,};
extern int values[4];
static unsigned int bits[4] = {1U << 7, 3U ^ 5U, ~0U};

int main(void) {
    if (sizeof values != 4 * sizeof(int)) return 1;
    if (values[0] != 6 || values[1] != 3 || values[2] != -20 || values[3] != 2) return 2;
    if (bits[0] != 128 || bits[1] != 6 || bits[2] != ~0U || bits[3]) return 3;
    values[1] = 11;
    bits[3] = 9;
    return values[1] != 11 || bits[3] != 9;
}
