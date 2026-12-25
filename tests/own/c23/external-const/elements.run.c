// N3096 6.3.1.2-3 and 6.7.10. Check conversions and a qualified element alias.
typedef const unsigned short Word;
Word words[] = {1, -1};
const bool flags[] = {0, -2};
const long long wide[3] = {4294967297LL, -3};

int main(void) {
    if (words[0] != 1 || words[1] != (unsigned short)-1) return 1;
    if (flags[0] || !flags[1]) return 2;
    return wide[0] != 4294967297LL || wide[1] != -3 || wide[2];
}
