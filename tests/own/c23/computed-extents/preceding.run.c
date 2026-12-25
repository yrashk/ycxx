// N3096 6.5.3.4 and 6.6. Only the types of the preceding objects matter.
int main(void) {
    const unsigned short width = 37;
    int first[sizeof width + 1] = {7}, second[sizeof first / sizeof(int) + 1] = {9};
    if (sizeof first != 3 * sizeof(int)) return 1;
    if (sizeof second != 4 * sizeof(int)) return 2;
    second[3] = first[0] + second[0];
    return first[2] != 0 || second[2] != 0 || second[3] != 16;
}
