// N3096 6.2.7 and 6.7.10p22-23. Only the first declarator needs inference.
extern int padded[4];
int first[] = {17, 25}, padded[] = {9}, next[sizeof first / sizeof(int)] = {3};
extern int padded[];
extern int next[2];

int main(void) {
    if (sizeof first != 2 * sizeof(int) || sizeof next != sizeof first) return 1;
    if (sizeof padded != 4 * sizeof(int)) return 2;
    if (padded[0] != 9 || padded[1] || padded[2] || padded[3]) return 3;
    return next[0] != 3 || next[1] != 0;
}
