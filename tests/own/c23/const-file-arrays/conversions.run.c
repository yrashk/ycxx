// N3096 6.3.1.2-3 and 6.7.10. Convert each element to its destination type.
static const bool flags[] = {0, 256, -1};
static const unsigned int masks[] = {-1, 0};
static const long long wide[] = {4294967297LL, -7};

int main(void) {
    if (flags[0] || !flags[1] || !flags[2]) return 1;
    if (masks[0] != ~0u || masks[1]) return 2;
    return wide[0] != 4294967297LL || wide[1] != -7;
}
