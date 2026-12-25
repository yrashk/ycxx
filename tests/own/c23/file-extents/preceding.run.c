// N3096 6.2.1p7 and 6.5.3.4. Each completed declarator is already visible.
int item, first[sizeof item / 2] = {7, 9}, second[sizeof first / sizeof item + 1] = {13};

int main(void) {
    if (sizeof first != 2 * sizeof(int)) return 1;
    if (sizeof second != 3 * sizeof(int)) return 2;
    if (second[0] != 13 || second[1] || second[2]) return 3;
    second[2] = first[0] + first[1];
    return second[2] != 16;
}
