// N3096 6.5.3.4 and 6.7.7. The elements are pointers, not their referents.
typedef const char *Text;

int main(void) {
    if (sizeof(int *[3]) != 3 * sizeof(int *)) return 1;
    if (sizeof(const char *const [2]) != 2 * sizeof(const char *)) return 2;
    return sizeof(Text[4]) != 4 * sizeof(Text);
}
