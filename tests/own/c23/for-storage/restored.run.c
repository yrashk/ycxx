// N3096 6.2.1 and 6.8.5.3. An inner signed typedef hides an unsigned typedef.
typedef unsigned int Word;

int main(void) {
    int i = 0;
    for (typedef int Word; i < 2; ++i) {
        Word value = -1;
        if (value >= 0) return 1;
    }
    Word restored = -1;
    return i != 2 || restored != ~0U;
}
