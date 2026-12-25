// N3096 6.2.7, 6.7.10 and 6.9.2. Omitted bounds retain prior complete types.
static const long values[4];
static const long values[] = {9, -1};
static const unsigned short zeros[3];
static const unsigned short zeros[] = {};
static const int empty[2] = {};

int main(void) {
    if (sizeof values != 4 * sizeof(long) || sizeof zeros != 3 * sizeof(short)) return 1;
    if (values[0] != 9 || values[1] != -1 || values[2] || values[3]) return 2;
    if (zeros[0] || zeros[1] || zeros[2]) return 3;
    return empty[0] || empty[1];
}
